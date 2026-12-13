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

        constexpr std::uint64_t first_csr_regnum = 65;
        constexpr std::uint64_t csr_count = 4096;
    }

    Debug::Debug(riscv_tlm::CPURV32 *cpu, Memory *mem, unsigned port)
            : sc_module(sc_core::sc_module_name("Debug")), dbg_mem(mem) {
        wait_for_gdb(port);
        serve(cpu, cpu->getRegisterBank());
    }

    Debug::Debug(riscv_tlm::CPURV64 *cpu, Memory *mem, unsigned port)
            : sc_module(sc_core::sc_module_name("Debug")), dbg_mem(mem) {
        wait_for_gdb(port);
        serve(cpu, cpu->getRegisterBank());
    }

    Debug::~Debug() {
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

        tlm::tlm_generic_payload trans;
        trans.set_command(tlm::TLM_READ_COMMAND);
        trans.set_address(addr);
        trans.set_data_ptr(data.data());
        trans.set_data_length(static_cast<unsigned>(len));
        unsigned got = dbg_mem->transport_dbg(trans);
        if (got == 0 && len != 0) {
            return "E14";   /* EFAULT: outside the main memory */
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

        tlm::tlm_generic_payload trans;
        trans.set_command(tlm::TLM_WRITE_COMMAND);
        trans.set_address(addr);
        trans.set_data_ptr(data.data());
        trans.set_data_length(static_cast<unsigned>(len));
        if (dbg_mem->transport_dbg(trans) != len) {
            return "E14";
        }
        return "OK";
    }

    /* Z0/Z1 (insert) and z0/z1 (remove) addr,kind: software and hardware breakpoints are the
       same here, the simulator checks the PC */
    std::string Debug::breakpoint(const std::string &packet) {
        if (packet.size() < 4 || (packet[1] != '0' && packet[1] != '1') || packet[2] != ',') {
            return "";   /* watchpoints are not supported */
        }
        auto comma = packet.find(',', 3);
        std::uint64_t addr = 0;
        if (!parse_number(packet.substr(3, comma == std::string::npos ? std::string::npos : comma - 3),
                          addr)) {
            return "E01";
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
        if (step) {
            cpu->CPU_step();
            return "S05";
        }
        unsigned count = 0;
        while (true) {
            if (cpu->CPU_step()) {
                return "S05";
            }
            if (breakpoints.count(static_cast<std::uint64_t>(regs->getPC())) != 0) {
                return "S05";
            }
            if (++count == interrupt_poll_interval) {
                count = 0;
                if (interrupt_requested()) {
                    return "S02";   /* SIGINT */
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
                    reply += reg_to_hex<T>(regs->getValue(i));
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
                                regs->setValue(i, value);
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
                    reply = reg_to_hex<T>(regs->getValue(static_cast<unsigned>(n)));
                } else if (n == 32) {
                    reply = reg_to_hex<T>(regs->getPC());
                } else if (n >= first_csr_regnum && n < first_csr_regnum + csr_count) {
                    reply = reg_to_hex<T>(regs->getCSR(static_cast<int>(n - first_csr_regnum)));
                } else {
                    reply = unavailable_register<T>();   /* no floating point registers */
                }
            } else if (cmd == 'P') {
                auto eq = packet.find('=');
                std::uint64_t n = 0;
                T value = 0;
                if (eq == std::string::npos || !parse_number(packet.substr(1, eq - 1), n) ||
                    !reg_from_hex<T>(packet.substr(eq + 1), value)) {
                    reply = "E01";
                } else if (n < 32) {
                    regs->setValue(static_cast<unsigned>(n), value);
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
                reply = "PacketSize=1000";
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
