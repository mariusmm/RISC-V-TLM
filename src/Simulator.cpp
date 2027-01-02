/*!
 \file Simulator.cpp
 \brief Top level simulation entity
 \author Màrius Montón
 \date September 2018
 */

#define SC_INCLUDE_DYNAMIC_PROCESSES

#include "systemc"

#include <algorithm>
#include <cctype>
#include <csignal>
#include <utility>
#include <vector>
#include <unistd.h>
#include <chrono>
#include <cstdint>

#include "CPU.h"
#include "BusCtrl.h"
#include "Trace.h"
#include "Timer.h"
#include "CLINT.h"
#include "UART.h"
#include "PLIC.h"
#include "IrqLine.h"
#include "DeviceTree.h"
#include "Debug.h"

#include "spdlog/spdlog.h"
#include "spdlog/sinks/basic_file_sink.h"


std::string filename;
bool debug_session = false;
unsigned gdb_port = riscv_tlm::Debug::DEFAULT_PORT;
bool mem_dump = false;
std::uint64_t dump_addr_st = 0;
std::uint64_t dump_addr_end = 0;
bool console_mode = false;
bool tohost_enabled = false;
std::uint64_t tohost_address = 0;
std::uint64_t max_time_ns = 0;
/* Temporal decoupling quantum in ns (-Q); 0 = the CPU synchronises after every instruction */
std::uint64_t quantum_ns = 1000;
bool sim_timed_out = false;
riscv_tlm::Profile profile_opt = riscv_tlm::Profile::Embedded;
/* Floating-point extensions (-F): none (default), F, or F and D */
riscv_tlm::FpExtension fp_opt = riscv_tlm::FpExtension::None;
/* Optional extensions (-X): Zba, Zbb, Zbs (b = the three), Zicond; all off by default */
riscv_tlm::IsaOptions isa_opt;
/* Main memory; 0 = the profile default (embedded: 16 MiB at 0, linux: 128 MiB at 0x80000000) */
std::uint64_t ram_base_opt = 0;
bool ram_base_set = false;
std::uint64_t ram_size_opt = 0;
/* Raw binaries to load (-l file@address), reset PC (-s), device tree address for a1 (-d) */
std::vector<std::pair<std::string, std::uint64_t>> raw_loads;
bool start_pc_set = false;
std::uint64_t start_pc_opt = 0;
bool dtb_set = false;
std::uint64_t dtb_address_opt = 0;
/* linux profile, generated device tree: kernel command line (-A), initrd (-i), copy to a file (-O) */
std::string bootargs_opt = "console=ttyS0 earlycon=sbi";
std::string initrd_file;
std::string dtb_out_file;

/* Exit codes, so that scripts and CI can tell the result of a run */
constexpr int EXIT_PASS = 0;
constexpr int EXIT_TEST_FAIL = 1;
constexpr int EXIT_NO_TOHOST = 2;
constexpr int EXIT_TIMEOUT = 3;

riscv_tlm::cpu_types_t cpu_type_opt = riscv_tlm::RV32;

/**
 * @class Simulator
 * This class instantiates all necessary modules, connects its ports and starts
 * the simulation.
 *
 * @brief Top simulation entity
 */
class Simulator : sc_core::sc_module {
public:
    riscv_tlm::CPU *cpu;
	riscv_tlm::Memory *MainMemory;
    riscv_tlm::BusCtrl *Bus;
    riscv_tlm::peripherals::Trace *trace;
    riscv_tlm::peripherals::Timer *timer;
    riscv_tlm::peripherals::CLINT *clint;
    riscv_tlm::peripherals::UART *uart;
    riscv_tlm::peripherals::PLIC *plic;
    riscv_tlm::peripherals::IrqLine *uart_irq;

	/*
	 * linux profile without -d: build the device tree from the configuration and put it 2 MiB
	 * below the end of the RAM (8-byte aligned), with the initrd (-i) just below it
	 */
	void loadDeviceTree(std::uint64_t ram_base, std::uint64_t ram_size, unsigned int xlen) {
		riscv_tlm::DeviceTreeConfig config;
		config.xlen = xlen;
		config.has_f = fp_opt != riscv_tlm::FpExtension::None;
		config.has_d = fp_opt == riscv_tlm::FpExtension::D;
		config.isa = isa_opt;
		config.ram_base = ram_base;
		config.ram_size = ram_size;
		config.bootargs = bootargs_opt;
		std::uint64_t dtb_address = ram_base + ram_size - (2ULL << 20);
		if (!initrd_file.empty()) {
			std::ifstream file(initrd_file, std::ios::binary | std::ios::ate);
			if (!file) {
				std::cerr << "Cannot open " << initrd_file << std::endl;
				exit(EXIT_FAILURE);
			}
			auto size = static_cast<std::uint64_t>(file.tellg());
			config.has_initrd = true;
			config.initrd_start = (dtb_address - size) & ~static_cast<std::uint64_t>(0xFFF);
			config.initrd_end = config.initrd_start + size;
			MainMemory->loadBinary(initrd_file, config.initrd_start);
		}
		std::vector<std::uint8_t> dtb = riscv_tlm::buildDeviceTree(config);
		MainMemory->loadData(dtb, dtb_address, "device tree");
		std::cout << "Device tree at 0x" << std::hex << dtb_address << std::dec << " (" << dtb.size()
		          << " bytes)" << std::endl;
		if (!dtb_out_file.empty()) {
			std::ofstream out(dtb_out_file, std::ios::binary);
			out.write(reinterpret_cast<const char *>(dtb.data()), static_cast<std::streamsize>(dtb.size()));
		}
		dtb_set = true;
		dtb_address_opt = dtb_address;
	}

	explicit Simulator(sc_core::sc_module_name const &name, riscv_tlm::cpu_types_t cpu_type_m): sc_module(name) {
		std::uint64_t start_PC;
		bool linux_profile = profile_opt == riscv_tlm::Profile::Linux;
		std::uint64_t ram_base = ram_base_set ? ram_base_opt : (linux_profile ? 0x80000000ULL : 0);
		std::uint64_t ram_size = ram_size_opt != 0 ? ram_size_opt
		                         : (linux_profile ? 128ULL << 20 : riscv_tlm::Memory::DEFAULT_SIZE);

		MainMemory = new riscv_tlm::Memory("Main_Memory", filename, ram_base, ram_size);
		for (const auto &[file, address] : raw_loads) {
			MainMemory->loadBinary(file, address);
		}
		if (linux_profile && !dtb_set) {
			loadDeviceTree(ram_base, ram_size, cpu_type_m == riscv_tlm::RV64 ? 64 : 32);
		}
		/* Reset PC: -s, else the entry point of the -f file, else the start of the RAM */
		if (start_pc_set) {
			start_PC = start_pc_opt;
		} else if (!filename.empty()) {
			start_PC = MainMemory->getEntryPoint();
		} else {
			start_PC = ram_base;
		}
		/* riscv-tests: an ELF file with a "tohost" symbol ends the run when it is written */
		std::uint64_t elf_tohost;
		if (!tohost_enabled && MainMemory->getToHostSymbol(elf_tohost)) {
			tohost_enabled = true;
			tohost_address = elf_tohost;
			std::cout << "tohost at 0x" << std::hex << tohost_address << std::dec << " (ELF symbol)" << std::endl;
		}

        cpu_type = cpu_type_m;

        /* The CPU reads the global quantum when it is built */
        tlm::tlm_global_quantum::instance().set(
                sc_core::sc_time(static_cast<double>(quantum_ns), sc_core::SC_NS));

        if (cpu_type == riscv_tlm::RV32) {
            cpu = new riscv_tlm::CPURV32("cpu", static_cast<std::uint32_t>(start_PC), debug_session, profile_opt,
                                         ram_base + ram_size, fp_opt, isa_opt);
        } else {
            cpu = new riscv_tlm::CPURV64("cpu", start_PC, debug_session, profile_opt, ram_base + ram_size,
                                         fp_opt, isa_opt);
        }
        if (dtb_set) {
            cpu->setBootArguments(0, dtb_address_opt);
        }

		Bus = new riscv_tlm::BusCtrl("BusCtrl");
		/* The legacy "any access at 0x90000000 or above ends the run" only in the embedded profile */
		Bus->setMemoryMap(ram_base, ram_size, !linux_profile);
		cpu->mem_intf->setMainMemory(ram_base, ram_size);
		if (tohost_enabled) {
			Bus->setToHost(tohost_address);
		}
		trace = new riscv_tlm::peripherals::Trace("Trace", console_mode);
		timer = new riscv_tlm::peripherals::Timer("Timer");
		clint = new riscv_tlm::peripherals::CLINT("CLINT");
		/* The UART: linux profile, on the PLIC, with the console from the start; embedded profile,
		   on MEIP, with the console from the program's first access to it */
		uart = new riscv_tlm::peripherals::UART("UART", linux_profile ? riscv_tlm::platform::UART_BASE
		                                                              : riscv_tlm::platform::EMBEDDED_UART_BASE,
		                                        linux_profile);
		plic = new riscv_tlm::peripherals::PLIC("PLIC");
		uart_irq = new riscv_tlm::peripherals::IrqLine("UART_IRQ", riscv_tlm::platform::EMBEDDED_UART_CAUSE);
		if (linux_profile) {
			uart->setIrqHandler([this](bool level) { plic->setSource(riscv_tlm::platform::UART_IRQ, level); });
		} else {
			uart->setIrqHandler([this](bool level) { uart_irq->set(level); });
		}

		cpu->instr_bus.bind(Bus->cpu_instr_socket);
		cpu->mem_intf->data_bus.bind(Bus->cpu_data_socket);

		Bus->memory_socket.bind(MainMemory->socket);
		Bus->trace_socket.bind(trace->socket);
		Bus->timer_socket.bind(timer->socket);
		Bus->clint_socket.bind(clint->socket);
		Bus->uart_socket.bind(uart->socket);
		Bus->plic_socket.bind(plic->socket);

		timer->irq_line.bind(cpu->irq_line_socket);
		clint->irq_line.bind(cpu->irq_line_socket);
		plic->irq_line.bind(cpu->irq_line_socket);
		uart_irq->irq_line.bind(cpu->irq_line_socket);

		if (debug_session) {
            if (cpu_type == riscv_tlm::RV32) {
                riscv_tlm::Debug Debug(dynamic_cast<riscv_tlm::CPURV32*>(cpu), Bus, gdb_port);
            } else {
                riscv_tlm::Debug Debug(dynamic_cast<riscv_tlm::CPURV64*>(cpu), Bus, gdb_port);
            }
		}
	}

	~Simulator() override {
	    /* After a timeout t0/t1 do not hold the signature range: do not dump */
	    if (mem_dump && !sim_timed_out) {
            MemoryDump();
        }
		delete MainMemory;
		delete cpu;
		delete Bus;
		delete trace;
		delete timer;
		delete clint;
		delete uart;
		delete plic;
		delete uart_irq;
	}

private:
    void MemoryDump() const {
	    std::cout << "********** MEMORY DUMP ***********\n";

        if (dump_addr_st == 0) {
            dump_addr_st = cpu->getStartDumpAddress();
        }

        if (dump_addr_end == 0) {
            dump_addr_end = cpu->getEndDumpAddress();
        }

        std::cout << "from 0x" << std::hex << dump_addr_st << " to 0x" << dump_addr_end << std::dec << "\n";

        if (dump_addr_end <= dump_addr_st || !MainMemory->contains(dump_addr_st, dump_addr_end - dump_addr_st)) {
            std::cout << "Invalid dump range, no signature written\n";
            return;
        }
        tlm::tlm_generic_payload trans;
        sc_core::sc_time delay;
        std::uint32_t data[4];

        trans.set_command(tlm::TLM_READ_COMMAND);
        trans.set_data_ptr(reinterpret_cast<unsigned char*>(data));
        trans.set_data_length(4);
        trans.set_streaming_width(4); // = data_length to indicate no streaming
        trans.set_byte_enable_ptr(nullptr); // 0 indicates unused
        trans.set_dmi_allowed(false); // Mandatory initial value
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

        /* Filename in format name.elf.hex should be name.signature_output */
        std::string base_filename = filename.substr(filename.find_last_of("/\\") + 1);
        std::string base_name = base_filename.substr(0, base_filename.find('.'));
        std::string local_name = base_name + ".signature.output";
        std::cout << "filename is " << local_name << '\n';

        std::ofstream signature_file;
        signature_file.open(local_name);

        for (std::uint64_t i = dump_addr_st; i < dump_addr_end; i = i + 4) {
            //trans.set_address(dump_addr + (i*4));
            trans.set_address(i);
            MainMemory->b_transport(trans, delay);
            signature_file << std::hex << std::setfill('0') << std::setw(8) << data[0] <<  "\n";
        }

        signature_file.close();
       }

private:
    riscv_tlm::cpu_types_t cpu_type;
};

Simulator *top;
std::shared_ptr<spdlog::logger> logger;

void intHandler(int dummy) {
	delete top;
	(void) dummy;
	//sc_stop();
	exit(-1);
}

void process_arguments(int argc, char *argv[]) {

	int c;
	long int debug_level;

	debug_session = false;
    cpu_type_opt = riscv_tlm::RV32;

	while ((c = getopt(argc, argv, "DTcE:B:L:f:R:H:M:Q:P:F:X:m:b:l:s:d:A:i:O:g:?")) != -1) {
		switch (c) {
		case 'D':
			debug_session = true;
			break;
		case 'g': {
			char *end = nullptr;
			unsigned long port = std::strtoul(optarg, &end, 10);
			if (end == optarg || *end != '\0' || port == 0 || port > 65535) {
				std::cerr << "Invalid GDB port: " << optarg << std::endl;
				exit(EXIT_FAILURE);
			}
			gdb_port = static_cast<unsigned>(port);
			debug_session = true;
			break;
		}
        case 'T':
            mem_dump = true;
            break;
        case 'c':
            console_mode = true;
            break;
        case 'H':
            tohost_enabled = true;
            tohost_address = std::strtoull(optarg, nullptr, 16);
            break;
        case 'm': {
            char *end = nullptr;
            unsigned long long mib = std::strtoull(optarg, &end, 10);
            if (end == optarg || *end != '\0' || mib == 0 || mib > (1ULL << 20)) {
                std::cerr << "Invalid memory size '" << optarg << "' (MiB)" << std::endl;
                exit(EXIT_FAILURE);
            }
            ram_size_opt = mib << 20;
            break;
        }
        case 'b':
            ram_base_opt = std::strtoull(optarg, nullptr, 16);
            ram_base_set = true;
            break;
        case 'l': {
            /* file@address */
            std::string arg(optarg);
            auto at = arg.rfind('@');
            if (at == std::string::npos || at == 0 || at + 1 == arg.size()) {
                std::cerr << "Use -l file@address (hex), not '" << arg << "'" << std::endl;
                exit(EXIT_FAILURE);
            }
            raw_loads.emplace_back(arg.substr(0, at), std::strtoull(arg.c_str() + at + 1, nullptr, 16));
            break;
        }
        case 's':
            start_pc_opt = std::strtoull(optarg, nullptr, 16);
            start_pc_set = true;
            break;
        case 'd':
            dtb_address_opt = std::strtoull(optarg, nullptr, 16);
            dtb_set = true;
            break;
        case 'A':
            bootargs_opt = optarg;
            break;
        case 'i':
            initrd_file = optarg;
            break;
        case 'O':
            dtb_out_file = optarg;
            break;
        case 'P':
            if (strcmp(optarg, "embedded") == 0) {
                profile_opt = riscv_tlm::Profile::Embedded;
            } else if (strcmp(optarg, "linux") == 0) {
                profile_opt = riscv_tlm::Profile::Linux;
            } else {
                std::cerr << "Unknown profile '" << optarg << "' (use embedded or linux)" << std::endl;
                exit(EXIT_FAILURE);
            }
            break;
        case 'F':
            if (strcmp(optarg, "none") == 0) {
                fp_opt = riscv_tlm::FpExtension::None;
            } else if (strcmp(optarg, "f") == 0 || strcmp(optarg, "F") == 0) {
                fp_opt = riscv_tlm::FpExtension::F;
            } else if (strcmp(optarg, "d") == 0 || strcmp(optarg, "D") == 0
                       || strcmp(optarg, "fd") == 0 || strcmp(optarg, "FD") == 0) {
                fp_opt = riscv_tlm::FpExtension::D;
            } else {
                std::cerr << "Unknown floating-point option '" << optarg << "' (use none, f or fd)" << std::endl;
                exit(EXIT_FAILURE);
            }
            break;
        case 'X': {
            /* Comma-separated list; each -X adds to the previous ones */
            std::string list(optarg);
            std::size_t start = 0;
            while (start <= list.size()) {
                std::size_t end = list.find(',', start);
                if (end == std::string::npos) {
                    end = list.size();
                }
                std::string ext = list.substr(start, end - start);
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
                if (ext == "b") {
                    isa_opt.zba = isa_opt.zbb = isa_opt.zbs = true;
                } else if (ext == "zba") {
                    isa_opt.zba = true;
                } else if (ext == "zbb") {
                    isa_opt.zbb = true;
                } else if (ext == "zbs") {
                    isa_opt.zbs = true;
                } else if (ext == "zicond") {
                    isa_opt.zicond = true;
                } else if (ext == "none") {
                    isa_opt = riscv_tlm::IsaOptions{};
                } else {
                    std::cerr << "Unknown extension '" << ext << "' in -X (use b, zba, zbb, zbs, zicond or none)"
                              << std::endl;
                    exit(EXIT_FAILURE);
                }
                start = end + 1;
            }
            break;
        }
        case 'M':
            max_time_ns = std::strtoull(optarg, nullptr, 10);
            break;
        case 'Q':
            quantum_ns = std::strtoull(optarg, nullptr, 10);
            break;
        case 'B':
            dump_addr_st = std::strtoull(optarg, nullptr, 16);
            break;
        case 'E':
            dump_addr_end = std::strtoull(optarg, nullptr, 16);
            break;
		case 'L':
			debug_level = std::strtol(optarg, nullptr, 10);

            if (debug_level >= 0) {
                spdlog::filename_t log_filename = SPDLOG_FILENAME_T("newlog.txt");
                logger = spdlog::create<spdlog::sinks::basic_file_sink_mt>("my_logger", log_filename, true);
                logger->set_pattern("%v");
                logger->set_level(spdlog::level::info);
            } else {
                logger = nullptr;
            }

			switch (debug_level) {
			case 3:
                logger->set_level(spdlog::level::info);
				break;
			case 2:
                logger->set_level(spdlog::level::warn);
				break;
			case 1:
                logger->set_level(spdlog::level::debug);
				break;
			case 0:
                logger->set_level(spdlog::level::err);
				break;
			default:
                logger->set_level(spdlog::level::info);
				break;
			}
			break;
		case 'f':
			filename = std::string(optarg);
			break;
        case 'R':
            if (strcmp(optarg, "32") == 0) {
                cpu_type_opt = riscv_tlm::RV32;
            } else {
                cpu_type_opt = riscv_tlm::RV64;
            }
            break;
		case '?':
			std::cout << "Usage: ./RISCV_TLM [options] program.(elf|hex)\n"
					<< "  -f <file>       program to run: ELF or Intel HEX (detected from the content)\n"
					<< "  -l <file>@<hex> load a raw binary at an address (repeatable)\n"
					<< "  -s <hex>        reset PC (default: entry point of the program, else the RAM base)\n"
					<< "  -d <hex>        device tree address: a0 = 0 (hart ID) and a1 = this address at reset\n"
					<< "                  (linux profile without -d: a device tree is generated near the end of the RAM)\n"
					<< "  -A <text>       generated device tree: kernel command line (default \"console=ttyS0 earlycon=sbi\")\n"
					<< "  -i <file>       generated device tree: load this initrd below the device tree\n"
					<< "  -O <file>       generated device tree: also write it to this file\n"
					<< "  -D              start a GDB debug session (port 1234)\n"
					<< "  -g <port>       start a GDB debug session on this TCP port\n"
					<< "  -L <level>      log level (0..3) to newlog.txt\n"
					<< "  -R <32|64>      CPU type (default 32)\n"
					<< "  -m <MiB>        main memory size (default 16 embedded, 128 linux)\n"
					<< "  -b <hex>        main memory base address (default 0 embedded, 80000000 linux)\n"
					<< "  -P <profile>    embedded (default): M-mode only, for bare metal and RTOS\n"
					<< "                  linux: M, S and U modes, for operating systems\n"
					<< "  -F <fp>         floating point: none (default), f (F extension) or fd (F and D)\n"
					<< "  -X <list>       optional extensions, comma-separated: zba, zbb, zbs (b = the three),\n"
					<< "                  zicond; none (default) turns them off. E.g. -X b,zicond\n"
					<< "  -T              dump the signature region at the end\n"
					<< "  -B <hex>/-E <hex> signature region start/end\n"
					<< "  -c              console mode: Trace to stdout, no prompt at the end\n"
					<< "  -H <hex>        tohost address: a write stops the run, 1 = pass\n"
					<< "                  (default: the tohost symbol of an ELF program, if any)\n"
					<< "  -M <ns>         stop after this simulated time (timeout)\n"
					<< "  -Q <ns>         temporal decoupling quantum (default 1000; 0 = synchronise after\n"
					<< "                  every instruction, slower). Timer interrupts keep their timing\n"
					<< "Exit codes: 0 pass, 1 test failed (tohost != 1),\n"
					<< "            2 stopped without a tohost write (with -H), 3 timeout\n";
			/* getopt also returns '?' for an unknown option (optopt is then set) */
			exit(optopt != 0 ? EXIT_FAILURE : 0);
		default:
			std::cout << "unknown" << std::endl;
		}
	}

	if (filename.empty() && optind < argc) {
		filename = std::string(argv[optind]);
	}
	if (filename.empty() && raw_loads.empty()) {
		std::cerr << "No input file. Use -? for help" << std::endl;
		exit(EXIT_FAILURE);
	}

	std::cout << "file: " << filename << '\n';
}

int sc_main(int argc, char *argv[]) {

  Performance *perf = Performance::getInstance();

	/* Capture Ctrl+C and finish the simulation */
	signal(SIGINT, intHandler);

	/* SystemC time resolution set to 1 ns*/
	sc_core::sc_set_time_resolution(1, sc_core::SC_NS);

	/* Parse and process program arguments. -f is mandatory */
	process_arguments(argc, argv);

    if (logger == nullptr) {
        spdlog::filename_t log_filename = SPDLOG_FILENAME_T("/dev/null");
        logger = spdlog::create<spdlog::sinks::basic_file_sink_mt>("my_logger", log_filename, true);
        logger->set_pattern("%v");
        logger->set_level(spdlog::level::info);
    }

	top = new Simulator("top", cpu_type_opt);

	auto start = std::chrono::steady_clock::now();
	if (max_time_ns > 0) {
		sc_core::sc_start(sc_core::sc_time(static_cast<double>(max_time_ns), sc_core::SC_NS));
	} else {
		sc_core::sc_start();
	}
	auto end = std::chrono::steady_clock::now();

	int exit_code = EXIT_PASS;
	if (sc_core::sc_get_status() != sc_core::SC_STOPPED) {
		std::cout << "TIMEOUT: simulation did not finish within " << max_time_ns << " ns" << std::endl;
		exit_code = EXIT_TIMEOUT;
		sim_timed_out = true;
	} else if (top->Bus->powerOffRequested()) {
		if (top->Bus->powerOffCode() != 0) {
			std::cout << "FAIL: power off with failure code " << top->Bus->powerOffCode() << std::endl;
			exit_code = EXIT_TEST_FAIL;
		}
	} else if (tohost_enabled) {
		if (!top->Bus->toHostWritten()) {
			std::cout << "FAIL: simulation stopped without a write to tohost" << std::endl;
			exit_code = EXIT_NO_TOHOST;
		} else if (top->Bus->toHostValue() != 1) {
			std::cout << "FAIL: test " << (top->Bus->toHostValue() >> 1) << " failed" << std::endl;
			exit_code = EXIT_TEST_FAIL;
		} else {
			std::cout << "PASS" << std::endl;
		}
	}

	std::chrono::duration<double> elapsed_seconds = end - start;
	/* The speed counts the time the CPU was running: not the time it waited in WFI, which
	   with the linux profile follows the host clock (e.g. a shell waiting for input) */
	double idle_seconds = std::min(perf->getIdleTime(), elapsed_seconds.count());
	double busy_seconds = elapsed_seconds.count() - idle_seconds;
	double instructions = busy_seconds > 0.0 ? static_cast<double>(perf->getInstructions()) / busy_seconds : 0.0;

	std::cout << "Total elapsed time: " << elapsed_seconds.count() << "s";
	if (idle_seconds >= 0.01) {
		std::cout << " (" << idle_seconds << "s waiting for interrupts in WFI)";
	}
	std::cout << std::endl;
	std::cout << "Simulated " << int(std::round(instructions)) << " instr/sec";
	if (idle_seconds >= 0.01) {
		std::cout << " (running time only)";
	}
	std::cout << std::endl;

	if (!mem_dump && !console_mode && isatty(STDIN_FILENO))
    {
        std::cout << "Press Enter to finish" << std::endl;
        std::cin.ignore();
    }

	// call all destructors, clean exit.
	delete top;

	return exit_code;
}
