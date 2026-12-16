/*!
 \file Debug.cpp
 \brief GDB connector
 \author Màrius Montón
 \date February 2021
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Debug.h"

namespace riscv_tlm {

    namespace {
        constexpr char hex_digits[] = "0123456789abcdef";

        /* Largest memory block for one m/M packet: fits the PacketSize announced in qSupported */
        constexpr std::size_t max_block = 2048;

        /* Instructions run between two checks for a Ctrl-C from GDB */
        constexpr unsigned interrupt_poll_interval = 1024;

        int hex_value(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }

        std::string to_hex(const unsigned char *data, std::size_t len) {
            std::string out;
            out.reserve(len * 2);
            for (std::size_t i = 0; i < len; i++) {
                out += hex_digits[data[i] >> 4];
                out += hex_digits[data[i] & 0xF];
            }
            return out;
        }

        /* Decodes hex text into bytes; false if the text is not whole bytes of hex */
        bool from_hex(const std::string &text, std::vector<unsigned char> &out) {
            if (text.size() % 2 != 0) {
                return false;
            }
            out.clear();
            for (std::size_t i = 0; i < text.size(); i += 2) {
                int hi = hex_value(text[i]);
                int lo = hex_value(text[i + 1]);
                if (hi < 0 || lo < 0) {
                    return false;
                }
                out.push_back(static_cast<unsigned char>((hi << 4) | lo));
            }
            return true;
        }

        /* A register value as GDB expects it: target byte order (little endian) */
        template<typename T>
        std::string reg_to_hex(T value) {
            unsigned char bytes[sizeof(T)] = {};
            for (std::size_t i = 0; i < sizeof(T); i++) {
                bytes[i] = static_cast<unsigned char>(value >> (8 * i));
            }
            return to_hex(bytes, sizeof(T));
        }

        template<typename T>
        bool reg_from_hex(const std::string &text, T &value) {
            std::vector<unsigned char> bytes;
            if (!from_hex(text, bytes) || bytes.size() != sizeof(T)) {
                return false;
            }
            value = 0;
            for (std::size_t i = 0; i < sizeof(T); i++) {
                value |= static_cast<T>(static_cast<T>(bytes[i]) << (8 * i));
            }
            return true;
        }

        /* A hex number (address, length, register number): false if the text is not one */
        bool parse_number(const std::string &text, std::uint64_t &value) {
            if (text.empty() || text.size() > 16) {
                return false;
            }
            value = 0;
            for (char c: text) {
                int v = hex_value(c);
                if (v < 0) {
                    return false;
                }
                value = (value << 4) | static_cast<std::uint64_t>(v);
            }
            return true;
        }

        std::string checksum(const std::string &payload) {
            unsigned sum = 0;
            for (char c: payload) {
                sum += static_cast<unsigned char>(c);
            }
            return {hex_digits[(sum >> 4) & 0xF], hex_digits[sum & 0xF]};
        }

        /* Number of hex digits GDB expects for a register of type T */
        template<typename T>
        std::string unavailable_register() {
            return std::string(sizeof(T) * 2, 'x');
        }

        constexpr std::uint64_t first_fpr_regnum = 33;    /* f0-f31: 33-64 */
        constexpr std::uint64_t first_csr_regnum = 65;
        constexpr std::uint64_t csr_count = 4096;

        /* fflags, frm and fcsr: 32-bit registers of the FPU feature, whatever XLEN is */
        bool is_fp_csr(std::uint64_t regnum) {
            return regnum >= first_csr_regnum + 1 && regnum <= first_csr_regnum + 3;
        }
    }

    namespace {
        /* GDB names of the integer registers (org.gnu.gdb.riscv.cpu) */
        constexpr const char *x_names[32] = {
                "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
                "fp", "s1", "a0", "a1", "a2", "a3", "a4", "a5",
                "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7",
                "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};

        /* GDB names of the floating-point registers (org.gnu.gdb.riscv.fpu) */
        constexpr const char *f_names[32] = {
                "ft0", "ft1", "ft2", "ft3", "ft4", "ft5", "ft6", "ft7",
                "fs0", "fs1", "fa0", "fa1", "fa2", "fa3", "fa4", "fa5",
                "fa6", "fa7", "fs2", "fs3", "fs4", "fs5", "fs6", "fs7",
                "fs8", "fs9", "fs10", "fs11", "ft8", "ft9", "ft10", "ft11"};

        std::string csr_name(int csr) {
            switch (csr) {
                case 0x100: return "sstatus";
                case 0x104: return "sie";
                case 0x105: return "stvec";
                case 0x106: return "scounteren";
                case 0x140: return "sscratch";
                case 0x141: return "sepc";
                case 0x142: return "scause";
                case 0x143: return "stval";
                case 0x144: return "sip";
                case 0x180: return "satp";
                case 0x300: return "mstatus";
                case 0x301: return "misa";
                case 0x302: return "medeleg";
                case 0x303: return "mideleg";
                case 0x304: return "mie";
                case 0x305: return "mtvec";
                case 0x306: return "mcounteren";
                case 0x310: return "mstatush";
                case 0x340: return "mscratch";
                case 0x341: return "mepc";
                case 0x342: return "mcause";
                case 0x343: return "mtval";
                case 0x344: return "mip";
                case 0xB00: return "mcycle";
                case 0xB02: return "minstret";
                case 0xB80: return "mcycleh";
                case 0xB82: return "minstreth";
                case 0xC00: return "cycle";
                case 0xC01: return "time";
                case 0xC02: return "instret";
                case 0xC80: return "cycleh";
                case 0xC81: return "timeh";
                case 0xC82: return "instreth";
                case 0xF11: return "mvendorid";
                case 0xF12: return "marchid";
                case 0xF13: return "mimpid";
                case 0xF14: return "mhartid";
                default: break;
            }
            if (csr >= 0x3A0 && csr <= 0x3AF) return "pmpcfg" + std::to_string(csr - 0x3A0);
            if (csr >= 0x3B0 && csr <= 0x3EF) return "pmpaddr" + std::to_string(csr - 0x3B0);
            if (csr >= 0x323 && csr <= 0x33F) return "mhpmevent" + std::to_string(csr - 0x320);
            if (csr >= 0xB03 && csr <= 0xB1F) return "mhpmcounter" + std::to_string(csr - 0xB00);
            if (csr >= 0xB83 && csr <= 0xB9F) return "mhpmcounter" + std::to_string(csr - 0xB80) + "h";
            if (csr >= 0xC03 && csr <= 0xC1F) return "hpmcounter" + std::to_string(csr - 0xC00);
            if (csr >= 0xC83 && csr <= 0xC9F) return "hpmcounter" + std::to_string(csr - 0xC80) + "h";
            std::string name = "csr";
            for (int shift = 8; shift >= 0; shift -= 4) {
                name += hex_digits[(csr >> shift) & 0xF];
            }
            return name;
        }
    }

    /* Target description: the integer registers, pc, the FP registers (with F) and the CSRs of
       this configuration */
    template<typename T>
    std::string Debug::target_description(const Registers<T> *regs) {
        const std::string bits = std::to_string(sizeof(T) * 8);
        std::string xml = "<?xml version=\"1.0\"?>\n<!DOCTYPE target SYSTEM \"gdb-target.dtd\">\n<target>\n";
        xml += std::string("<architecture>riscv:rv") + bits + "</architecture>\n";
        xml += "<feature name=\"org.gnu.gdb.riscv.cpu\">\n";
        for (unsigned i = 0; i < 32; i++) {
            const char *type = i == 1 ? "code_ptr" : i == 2 ? "data_ptr" : "int";
            xml += std::string("<reg name=\"") + x_names[i] + "\" bitsize=\"" + bits + "\" type=\"" + type
                   + "\" regnum=\"" + std::to_string(i) + "\"/>\n";
        }
        xml += "<reg name=\"pc\" bitsize=\"" + bits + "\" type=\"code_ptr\" regnum=\"32\"/>\n</feature>\n";
        if (regs->hasF()) {
            /* FLEN-bit registers: a double register shows as a union of float and double */
            xml += "<feature name=\"org.gnu.gdb.riscv.fpu\">\n";
            std::string type = "ieee_single";
            std::string flen = "32";
            if (regs->hasD()) {
                xml += "<union id=\"riscv_double\"><field name=\"float\" type=\"ieee_single\"/>"
                       "<field name=\"double\" type=\"ieee_double\"/></union>\n";
                type = "riscv_double";
                flen = "64";
            }
            for (unsigned i = 0; i < 32; i++) {
                xml += std::string("<reg name=\"") + f_names[i] + "\" bitsize=\"" + flen + "\" type=\"" + type
                       + "\" regnum=\"" + std::to_string(first_fpr_regnum + i) + "\"/>\n";
            }
            const char *fp_csrs[3] = {"fflags", "frm", "fcsr"};
            for (unsigned i = 0; i < 3; i++) {
                xml += std::string("<reg name=\"") + fp_csrs[i] + "\" bitsize=\"32\" type=\"int\" regnum=\""
                       + std::to_string(first_csr_regnum + 1 + i) + "\"/>\n";
            }
            xml += "</feature>\n";
        }
        xml += "<feature name=\"org.gnu.gdb.riscv.csr\">\n";
        for (int csr = 0; csr < static_cast<int>(csr_count); csr++) {
            if (regs->csrImplemented(csr) && !is_fp_csr(first_csr_regnum + static_cast<std::uint64_t>(csr))) {
                xml += "<reg name=\"" + csr_name(csr) + "\" bitsize=\"" + bits + "\" type=\"int\" regnum=\""
                       + std::to_string(first_csr_regnum + static_cast<std::uint64_t>(csr)) + "\"/>\n";
            }
        }
        xml += "</feature>\n</target>\n";
        return xml;
    }

    Debug::Debug(riscv_tlm::CPURV32 *cpu, BusCtrl *bus, unsigned port)
            : sc_module(sc_core::sc_module_name("Debug")), dbg_bus(bus), mem_intf(cpu->mem_intf) {
        target_xml = target_description(cpu->getRegisterBank());
        wait_for_gdb(port);
        serve(cpu, cpu->getRegisterBank());
    }

    Debug::Debug(riscv_tlm::CPURV64 *cpu, BusCtrl *bus, unsigned port)
            : sc_module(sc_core::sc_module_name("Debug")), dbg_bus(bus), mem_intf(cpu->mem_intf) {
        target_xml = target_description(cpu->getRegisterBank());
        wait_for_gdb(port);
        serve(cpu, cpu->getRegisterBank());
    }

    Debug::~Debug() {
        mem_intf->setWatchpoints(nullptr);
        if (conn >= 0) {
            close(conn);
        }
        if (listen_sock >= 0) {
            close(listen_sock);
        }
    }

    void Debug::wait_for_gdb(unsigned port) {
        listen_sock = socket(AF_INET, SOCK_STREAM, 0);
        if (listen_sock < 0) {
            SC_REPORT_FATAL("Debug", (std::string("socket: ") + std::strerror(errno)).c_str());
        }

        int optval = 1;
        setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(static_cast<std::uint16_t>(port));

        if (bind(listen_sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0 ||
            listen(listen_sock, 1) < 0) {
            SC_REPORT_FATAL("Debug", ("cannot listen on port " + std::to_string(port) + ": " +
                                      std::strerror(errno)).c_str());
        }

        std::cout << "Waiting for GDB on port " << port << std::endl;
        socklen_t len = sizeof(addr);
        conn = accept(listen_sock, reinterpret_cast<sockaddr *>(&addr), &len);
        if (conn < 0) {
            SC_REPORT_FATAL("Debug", (std::string("accept: ") + std::strerror(errno)).c_str());
        }
        std::cout << "GDB connected" << std::endl;
    }

    /* Appends what the socket has to the input buffer; false when the connection is closed */
    bool Debug::read_more() {
        char buf[4096];
        ssize_t n;
        do {
            n = recv(conn, buf, sizeof(buf), 0);
        } while (n < 0 && errno == EINTR);
        if (n <= 0) {
            connection_closed = true;
            return false;
        }
        inbuf.append(buf, static_cast<std::size_t>(n));
        return true;
    }

    /* Next packet payload, acknowledged; false when the connection is closed */
    bool Debug::get_packet(std::string &packet) {
        while (true) {
            /* Drop acknowledgements, Ctrl-C while stopped and noise before the packet start */
            auto start = inbuf.find('$');
            if (start == std::string::npos) {
                inbuf.clear();
            } else {
                inbuf.erase(0, start);
                auto hash = inbuf.find('#');
                if (hash != std::string::npos && inbuf.size() >= hash + 3) {
                    std::string payload = inbuf.substr(1, hash - 1);
                    std::string sum = inbuf.substr(hash + 1, 2);
                    inbuf.erase(0, hash + 3);
                    if (sum.size() == 2 && hex_value(sum[0]) >= 0 && hex_value(sum[1]) >= 0 &&
                        std::strtoul(sum.c_str(), nullptr, 16) ==
                        std::strtoul(checksum(payload).c_str(), nullptr, 16)) {
                        send(conn, "+", 1, MSG_NOSIGNAL);
                        packet = payload;
                        return true;
                    }
                    send(conn, "-", 1, MSG_NOSIGNAL);   /* bad checksum: GDB sends it again */
                    continue;
                }
            }
            if (!read_more()) {
                return false;
            }
        }
    }

    /* True if GDB sent Ctrl-C (0x03) or closed the connection; does not block */
    bool Debug::interrupt_requested() {
        pollfd pfd{conn, POLLIN, 0};
        if (poll(&pfd, 1, 0) > 0) {
            if (!read_more()) {
                return true;
            }
        }
        auto pos = inbuf.find('\x03');
        if (pos != std::string::npos) {
            inbuf.erase(pos, 1);
            return true;
        }
        return false;
    }

    void Debug::put_packet(const std::string &payload) {
        std::string frame = "$" + payload + "#" + checksum(payload);
        std::size_t sent = 0;
        while (sent < frame.size()) {
            ssize_t n = send(conn, frame.data() + sent, frame.size() - sent, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) {
                continue;
            }
            if (n <= 0) {
                connection_closed = true;
                return;
            }
            sent += static_cast<std::size_t>(n);
        }
    }

    /* m addr,len */
    std::string Debug::read_memory(const std::string &args) {
        auto comma = args.find(',');
        std::uint64_t addr = 0;
        std::uint64_t len = 0;
        if (comma == std::string::npos || !parse_number(args.substr(0, comma), addr) ||
            !parse_number(args.substr(comma + 1), len)) {
            return "E01";
        }
        len = std::min<std::uint64_t>(len, max_block);
        std::vector<unsigned char> data(len);

        unsigned got = access_memory(addr, data.data(), static_cast<unsigned>(len), false);
        if (got == 0 && len != 0) {
            return "E14";   /* EFAULT: not mapped, or nothing at the address */
        }
        return to_hex(data.data(), got);
    }

    /* M addr,len:data */
    std::string Debug::write_memory(const std::string &args) {
        auto comma = args.find(',');
        auto colon = args.find(':');
        std::uint64_t addr = 0;
        std::uint64_t len = 0;
        std::vector<unsigned char> data;
        if (comma == std::string::npos || colon == std::string::npos || colon < comma ||
            !parse_number(args.substr(0, comma), addr) ||
            !parse_number(args.substr(comma + 1, colon - comma - 1), len) ||
            !from_hex(args.substr(colon + 1), data) || data.size() != len) {
            return "E01";
        }
        if (len == 0) {
            return "OK";
        }

        if (access_memory(addr, data.data(), static_cast<unsigned>(len), true) != len) {
            return "E14";
        }
        return "OK";
    }

    /* Memory access at a virtual address, page by page: the MMU translates it as a data access
       in the current mode (without permission checks) and the bus routes it */
    unsigned Debug::access_memory(std::uint64_t addr, unsigned char *data, unsigned len, bool write) {
        constexpr std::uint64_t page = 4096;
        AddressTranslator *mmu = mem_intf->getTranslator();
        unsigned done = 0;
        while (done < len) {
            std::uint64_t vaddr = addr + done;
            auto chunk = static_cast<unsigned>(std::min<std::uint64_t>(len - done, page - (vaddr % page)));
            std::uint64_t paddr = vaddr;
            if (mmu != nullptr && !mmu->debugTranslate(vaddr, paddr)) {
                break;
            }
            tlm::tlm_generic_payload trans;
            trans.set_command(write ? tlm::TLM_WRITE_COMMAND : tlm::TLM_READ_COMMAND);
            trans.set_address(paddr);
            trans.set_data_ptr(data + done);
            trans.set_data_length(chunk);
            unsigned n = dbg_bus->transport_dbg(trans);
            done += n;
            if (n < chunk) {
                break;
            }
        }
        return done;
    }

    /* qXfer:features:read:target.xml:offset,length */
    std::string Debug::read_features(const std::string &packet) const {
        const std::string prefix = "qXfer:features:read:target.xml:";
        if (packet.rfind(prefix, 0) != 0) {
            return "E00";   /* no other annex */
        }
        std::string args = packet.substr(prefix.size());
        auto comma = args.find(',');
        std::uint64_t offset = 0;
        std::uint64_t length = 0;
        if (comma == std::string::npos || !parse_number(args.substr(0, comma), offset) ||
            !parse_number(args.substr(comma + 1), length)) {
            return "E01";
        }
        if (offset >= target_xml.size()) {
            return "l";
        }
        std::string part = target_xml.substr(offset, length);
        return (offset + part.size() >= target_xml.size() ? "l" : "m") + part;
    }

    /* Stop reply after a resume: a watchpoint hit names its kind and address */
    std::string Debug::stop_reply(const char *signal) {
        if (!watchpoints.hit) {
            return std::string("S") + signal;
        }
        watchpoints.hit = false;
        const char *kind = watchpoints.hit_kind == Watchpoints::Kind::Write ? "watch"
                         : watchpoints.hit_kind == Watchpoints::Kind::Read ? "rwatch" : "awatch";
        std::string addr;
        std::uint64_t value = watchpoints.hit_addr;
        do {
            addr.insert(addr.begin(), hex_digits[value & 0xF]);
            value >>= 4;
        } while (value != 0);
        return std::string("T") + signal + kind + ":" + addr + ";";
    }

    /* Z0/Z1 (insert) and z0/z1 (remove) addr,kind: software and hardware breakpoints are the
       same here, the simulator checks the PC */
    std::string Debug::breakpoint(const std::string &packet) {
        if (packet.size() < 4 || packet[1] < '0' || packet[1] > '4' || packet[2] != ',') {
            return "";
        }
        auto comma = packet.find(',', 3);
        std::uint64_t addr = 0;
        if (!parse_number(packet.substr(3, comma == std::string::npos ? std::string::npos : comma - 3),
                          addr)) {
            return "E01";
        }
        if (packet[1] >= '2') {
            /* Z2 write, Z3 read, Z4 access watchpoint: addr,length */
            auto end = packet.find_first_of(";", comma + 1);
            std::uint64_t length = 0;
            if (comma == std::string::npos || !parse_number(packet.substr(comma + 1,
                    end == std::string::npos ? std::string::npos : end - comma - 1), length) || length == 0) {
                return "E01";
            }
            auto kind = packet[1] == '2' ? Watchpoints::Kind::Write
                      : packet[1] == '3' ? Watchpoints::Kind::Read : Watchpoints::Kind::Access;
            if (packet[0] == 'Z') {
                watchpoints.insert(addr, length, kind);
            } else {
                watchpoints.remove(addr, length, kind);
            }
            /* No check on the memory path while there are no watchpoints */
            mem_intf->setWatchpoints(watchpoints.empty() ? nullptr : &watchpoints);
            return "OK";
        }
        if (packet[0] == 'Z') {
            breakpoints.insert(addr);
        } else {
            breakpoints.erase(addr);
        }
        return "OK";
    }

    /* Runs one instruction (step) or until a breakpoint, an EBREAK that stops the simulation or
       a Ctrl-C; returns the stop reply */
    template<typename T>
    std::string Debug::resume(CPU *cpu, Registers<T> *regs, bool step) {
        watchpoints.hit = false;
        if (step) {
            cpu->CPU_step();
            return stop_reply("05");
        }
        unsigned count = 0;
        while (true) {
            if (cpu->CPU_step() || watchpoints.hit) {
                return stop_reply("05");
            }
            if (breakpoints.count(static_cast<std::uint64_t>(regs->getPC())) != 0) {
                return stop_reply("05");
            }
            if (++count == interrupt_poll_interval) {
                count = 0;
                if (interrupt_requested()) {
                    return stop_reply("02");   /* SIGINT */
                }
            }
        }
    }

    template<typename T>
    void Debug::serve(CPU *cpu, Registers<T> *regs) {
        std::string packet;

        while (!connection_closed && get_packet(packet)) {
            std::string reply;
            const char cmd = packet.empty() ? '\0' : packet[0];

            if (packet == "?") {
                reply = "S05";
            } else if (cmd == 'g') {
                for (unsigned i = 0; i < 32; i++) {
                    reply += reg_to_hex<T>(regs->peekValue(i));
                }
                reply += reg_to_hex<T>(regs->getPC());
            } else if (cmd == 'G') {
                const std::size_t width = sizeof(T) * 2;
                if (packet.size() < 1 + 33 * width) {
                    reply = "E01";
                } else {
                    T value = 0;
                    bool ok = true;
                    for (unsigned i = 0; i < 33 && ok; i++) {
                        ok = reg_from_hex<T>(packet.substr(1 + i * width, width), value);
                        if (ok) {
                            if (i < 32) {
                                regs->pokeValue(i, value);
                            } else {
                                regs->setPC(value);
                            }
                        }
                    }
                    reply = ok ? "OK" : "E01";
                }
            } else if (cmd == 'p') {
                std::uint64_t n = 0;
                if (!parse_number(packet.substr(1), n)) {
                    reply = "E01";
                } else if (n < 32) {
                    reply = reg_to_hex<T>(regs->peekValue(static_cast<unsigned>(n)));
                } else if (n == 32) {
                    reply = reg_to_hex<T>(regs->getPC());
                } else if (n < first_fpr_regnum + 32 && regs->hasF()) {   // n > 32 here: an FP register
                    auto f = static_cast<unsigned>(n - first_fpr_regnum);
                    reply = regs->hasD() ? reg_to_hex<std::uint64_t>(regs->peekFReg(f))
                                         : reg_to_hex<std::uint32_t>(static_cast<std::uint32_t>(regs->peekFReg(f)));
                } else if (is_fp_csr(n) && regs->hasF()) {
                    reply = reg_to_hex<std::uint32_t>(static_cast<std::uint32_t>(
                            regs->getCSR(static_cast<int>(n - first_csr_regnum))));
                } else if (n >= first_csr_regnum && n < first_csr_regnum + csr_count) {
                    reply = reg_to_hex<T>(regs->getCSR(static_cast<int>(n - first_csr_regnum)));
                } else {
                    reply = unavailable_register<T>();   /* no floating point registers */
                }
            } else if (cmd == 'P') {
                auto eq = packet.find('=');
                std::uint64_t n = 0;
                T value = 0;
                std::uint64_t f_value = 0;
                std::uint32_t value32 = 0;
                bool parsed = eq != std::string::npos && parse_number(packet.substr(1, eq - 1), n);
                const bool fpr = parsed && regs->hasF() && n >= first_fpr_regnum && n < first_fpr_regnum + 32;
                const bool fp_csr = parsed && regs->hasF() && is_fp_csr(n);
                if (fpr) {
                    /* FLEN bits */
                    if (regs->hasD()) {
                        parsed = reg_from_hex<std::uint64_t>(packet.substr(eq + 1), f_value);
                    } else {
                        parsed = reg_from_hex<std::uint32_t>(packet.substr(eq + 1), value32);
                        f_value = value32;
                    }
                } else if (fp_csr) {
                    parsed = reg_from_hex<std::uint32_t>(packet.substr(eq + 1), value32);
                } else if (parsed) {
                    parsed = reg_from_hex<T>(packet.substr(eq + 1), value);
                }
                if (!parsed) {
                    reply = "E01";
                } else if (fpr) {
                    regs->pokeFReg(static_cast<unsigned>(n - first_fpr_regnum), f_value);
                    reply = "OK";
                } else if (fp_csr) {
                    regs->setCSR(static_cast<int>(n - first_csr_regnum), static_cast<T>(value32));
                    reply = "OK";
                } else if (n < 32) {
                    regs->pokeValue(static_cast<unsigned>(n), value);
                    reply = "OK";
                } else if (n == 32) {
                    regs->setPC(value);
                    reply = "OK";
                } else if (n >= first_csr_regnum && n < first_csr_regnum + csr_count) {
                    regs->setCSR(static_cast<int>(n - first_csr_regnum), value);
                    reply = "OK";
                } else {
                    reply = "E01";
                }
            } else if (cmd == 'm') {
                reply = read_memory(packet.substr(1));
            } else if (cmd == 'M') {
                reply = write_memory(packet.substr(1));
            } else if (cmd == 'c' || cmd == 's' || cmd == 'C' || cmd == 'S') {
                /* c [addr], s [addr]; C sig[;addr], S sig[;addr]: the signal is ignored */
                std::string addr_text;
                if (cmd == 'c' || cmd == 's') {
                    addr_text = packet.substr(1);
                } else if (auto semi = packet.find(';'); semi != std::string::npos) {
                    addr_text = packet.substr(semi + 1);
                }
                std::uint64_t addr = 0;
                if (!addr_text.empty() && parse_number(addr_text, addr)) {
                    regs->setPC(static_cast<T>(addr));
                }
                reply = resume(cpu, regs, cmd == 's' || cmd == 'S');
            } else if (packet == "vCont?") {
                reply = "vCont;c;C;s;S";
            } else if (packet.rfind("vCont;", 0) == 0) {
                /* Single thread: the first action applies */
                const char action = packet.size() > 6 ? packet[6] : '\0';
                if (action == 'c' || action == 'C') {
                    reply = resume(cpu, regs, false);
                } else if (action == 's' || action == 'S') {
                    reply = resume(cpu, regs, true);
                } else {
                    reply = "";
                }
            } else if (cmd == 'Z' || cmd == 'z') {
                reply = breakpoint(packet);
            } else if (packet.rfind("qSupported", 0) == 0) {
                reply = "PacketSize=1000;qXfer:features:read+";
            } else if (packet.rfind("qXfer:features:read:", 0) == 0) {
                reply = read_features(packet);
            } else if (cmd == 'H') {
                reply = "OK";   /* single thread */
            } else if (packet == "qAttached") {
                reply = "0";    /* GDB started the process: quitting kills it */
            } else if (packet == "qSymbol::") {
                reply = "OK";
            } else if (cmd == 'D') {
                put_packet("OK");
                std::cout << "GDB detached, ending the simulation" << std::endl;
                return;
            } else if (cmd == 'k' || packet.rfind("vKill", 0) == 0) {
                if (cmd != 'k') {
                    put_packet("OK");
                }
                std::cout << "GDB killed the program, ending the simulation" << std::endl;
                std::exit(0);
            } else {
                reply = "";   /* not supported: the protocol asks for an empty reply */
            }

            if (connection_closed) {
                break;
            }
            put_packet(reply);
        }
        std::cout << "GDB connection closed, ending the simulation" << std::endl;
    }

}
