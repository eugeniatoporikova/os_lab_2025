import math
import os
from pathlib import Path
import select
import socket
import struct
import subprocess
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / os.environ.get("LAB6_BUILD", "build")


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def receive_exact(sock, size):
    data = b""
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            raise ConnectionError("Truncated message")
        data += chunk
    return data


class Lab6Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.nodes = []
        cls.ports = []
        for threads in (3, 4):
            port = free_port()
            process = subprocess.Popen([str(BUILD / "server"), "--port", str(port),
                                        "--tnum", str(threads)], stdout=subprocess.PIPE,
                                       stderr=subprocess.PIPE, text=True)
            cls.nodes.append(process)
            ready, _, _ = select.select([process.stdout], [], [], 5)
            if not ready or "Server listening" not in process.stdout.readline():
                process.terminate()
                out, err = process.communicate(timeout=3)
                raise RuntimeError(f"Server startup failed: {out} {err}")
            cls.ports.append(port)
        cls.servers = Path(cls.temp.name) / "servers.txt"
        cls.servers.write_text("".join(f"127.0.0.1:{port}\n" for port in cls.ports))

    @classmethod
    def tearDownClass(cls):
        for process in cls.nodes:
            process.terminate()
            process.communicate(timeout=5)
        cls.temp.cleanup()

    def client(self, k, mod, path=None):
        return subprocess.run([str(BUILD / "client"), "--k", str(k), "--mod", str(mod),
                               "--servers", str(path or self.servers)],
                              capture_output=True, text=True, timeout=15)

    def assert_factorial(self, k, mod):
        result = self.client(k, mod)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), f"answer: {math.factorial(k) % mod}")

    def test_factorial_two_servers(self):
        self.assert_factorial(10, 1000)

    def test_uneven_ranges(self):
        self.assert_factorial(17, 1000003)

    def test_zero_factorial(self):
        self.assert_factorial(0, 17)

    def test_one_factorial(self):
        self.assert_factorial(1, 97)

    def test_mod_one(self):
        self.assert_factorial(20, 1)

    def test_more_threads_than_factors(self):
        self.assert_factorial(3, 101)

    def test_uint64_modulus(self):
        self.assert_factorial(100, 2**64 - 1)

    def test_many_inputs(self):
        for k, mod in [(2, 3), (5, 29), (16, 7), (30, 1000000007), (200, 2**64 - 59)]:
            with self.subTest(k=k, mod=mod):
                self.assert_factorial(k, mod)

    def test_invalid_client_numbers(self):
        for k, mod in [(-1, 7), ("1x", 7), (2**64, 7), (1, 0), (1, -3), (1, ""), ("", 3)]:
            with self.subTest(k=k, mod=mod):
                result = self.client(k, mod)
                self.assertNotEqual(result.returncode, 0)
                self.assertNotIn("answer:", result.stdout)

    def test_invalid_server_list(self):
        for text in ["", "localhost:20001\n", "127.0.0.1:0\n", "127.0.0.1:65536\n",
                     "127.0.0.1:-1\n", "127.0.0.1:12x\n", "999.1.1.1:22\n",
                     "127.0.0.1:20001 junk\n", "127.0.0.1:20001\n" * 257]:
            with self.subTest(text=text[:40]):
                path = Path(self.temp.name) / "invalid.txt"
                path.write_text(text)
                self.assertNotEqual(self.client(5, 7, path).returncode, 0)
        self.assertNotEqual(self.client(5, 7, Path(self.temp.name) / "missing").returncode, 0)

    def test_unreachable_server(self):
        with socket.socket() as reserved:
            reserved.bind(("127.0.0.1", 0))
            path = Path(self.temp.name) / "offline.txt"
            path.write_text(f"127.0.0.1:{reserved.getsockname()[1]}\n")
            result = self.client(10, 17, path)
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("answer:", result.stdout)

    def test_fragmented_request(self):
        payload = struct.pack("!QQQ", 4, 8, 1009)
        with socket.create_connection(("127.0.0.1", self.ports[0]), timeout=5) as sock:
            for byte in payload:
                sock.sendall(bytes([byte]))
                time.sleep(.001)
            result, = struct.unpack("!Q", receive_exact(sock, 8))
        self.assertEqual(result, math.prod(range(4, 9)) % 1009)

    def test_incomplete_and_zero_mod_requests(self):
        with socket.create_connection(("127.0.0.1", self.ports[0]), timeout=5) as sock:
            sock.sendall(b"\x00\x01")
        with socket.create_connection(("127.0.0.1", self.ports[0]), timeout=5) as sock:
            sock.sendall(struct.pack("!QQQ", 1, 10, 0))
            self.assertEqual(sock.recv(8), b"")
        self.assert_factorial(10, 101)

    def test_uint64_range_end(self):
        maximum = 2**64 - 1
        with socket.create_connection(("127.0.0.1", self.ports[0]), timeout=5) as sock:
            sock.sendall(struct.pack("!QQQ", maximum - 2, maximum, maximum - 58))
            answer, = struct.unpack("!Q", receive_exact(sock, 8))
        self.assertEqual(answer, math.prod(range(maximum - 2, maximum + 1)) % (maximum - 58))

    def fake_servers(self, broken=False):
        barrier = threading.Barrier(2)
        errors = []
        tasks = []
        listeners = []
        workers = []

        def worker(listener):
            try:
                with listener:
                    conn, _ = listener.accept()
                    with conn:
                        conn.settimeout(5)
                        begin, end, mod = struct.unpack("!QQQ", receive_exact(conn, 24))
                        tasks.append((begin, end))
                        barrier.wait(timeout=3)
                        answer = math.prod(range(begin, end + 1)) % mod
                        data = struct.pack("!Q", answer)
                        if broken:
                            conn.sendall(data[:3])
                            return
                        for byte in data:
                            conn.sendall(bytes([byte]))
                            time.sleep(.001)
            except Exception as error:
                errors.append(error)

        try:
            for _ in range(2):
                listener = socket.socket()
                listener.bind(("127.0.0.1", 0))
                listener.listen(1)
                listener.settimeout(5)
                listeners.append(listener)
                thread = threading.Thread(target=worker, args=(listener,))
                thread.start()
                workers.append(thread)
            path = Path(self.temp.name) / "fake.txt"
            path.write_text("".join(f"127.0.0.1:{s.getsockname()[1]}\n" for s in listeners))
            result = self.client(10, 1009, path)
            for thread in workers:
                thread.join(timeout=6)
                self.assertFalse(thread.is_alive())
            self.assertFalse(errors, errors)
            self.assertEqual(sorted(tasks), [(1, 5), (6, 10)])
            return result
        finally:
            for listener in listeners:
                listener.close()

    def test_parallel_connections_and_fragmented_responses(self):
        result = self.fake_servers()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), f"answer: {math.factorial(10) % 1009}")

    def test_truncated_response(self):
        result = self.fake_servers(broken=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("answer:", result.stdout)

    def test_invalid_server_arguments(self):
        for args in [[], ["--port", "0", "--tnum", "2"], ["--port", "65536", "--tnum", "2"],
                     ["--port", "20001", "--tnum", "0"], ["--port", "20001", "--tnum", "257"],
                     ["--port", "20001", "--tnum", "abc"]]:
            with self.subTest(args=args):
                result = subprocess.run([str(BUILD / "server"), *args],
                                        capture_output=True, text=True, timeout=3)
                self.assertNotEqual(result.returncode, 0)

    def test_common_library(self):
        executable = str(Path(self.temp.name) / "test_common")
        flags = os.environ.get("LAB6_TEST_FLAGS", "").split()
        subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread", *flags,
                        "-I" + str(ROOT / "src"), str(ROOT / "tests/test_common.c"),
                        str(BUILD / "libcommon.a"), "-o", executable], check=True)
        subprocess.run([executable], check=True, timeout=5)


if __name__ == "__main__":
    unittest.main(verbosity=2)
