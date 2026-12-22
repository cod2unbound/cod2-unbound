#!/usr/bin/env python3
"""Use a local UDP peer to test the actual Network.framework transport."""
import os, pathlib, socket, subprocess, threading, time
root = pathlib.Path(__file__).resolve().parents[2]
out = pathlib.Path(os.environ['COD2_LAUNCHER_TEST_OUTPUT']) / 'network' if 'COD2_LAUNCHER_TEST_OUTPUT' in os.environ else root / 'output/ws25/network'
subprocess.run([str(root/'scripts/build-launcher.sh'), str(out), '--network-test'], check=True)
fixture = (root/'tests/launcher/fixtures/status.bin').read_bytes()
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
    peer.bind(('127.0.0.1', 0)); peer.settimeout(3)
    port = peer.getsockname()[1]
    def answer():
        for turn in range(3):
            # Both questions go out together: neither waits for the other's answer.
            asked = [peer.recvfrom(65535) for _ in range(2)]
            assert all(data.startswith(b'\xff'*4) for data, _ in asked)
            asked.sort(key=lambda question: not question[0][4:].startswith(b'getstatus '))
            assert asked[0][0][4:].startswith(b'getstatus ') and asked[1][0][4:].startswith(b'getinfo ')
            for index, (_, address) in enumerate(asked, turn * 2):
                reply_to(index, address)
    def reply_to(index, address):
        if index < 2:
            reply = fixture
        elif index < 4:
            header = b'statusResponse' if index == 2 else b'infoResponse'
            competitive = b'1' if index == 2 else b'0'
            reply = b'\xff'*4 + header + b'\n\\protocol\\120\\fs_game\\\\g_competitive\\' + competitive + b'\n'
        elif index == 4:
            reply = b'\xff'*4 + b'statusResponse\n\\protocol\\120\\fs_game\\\\g_competitive\\1\\g_competitive\\0\n'
        else:
            reply = b'\xff'*4 + b'infoResponse\n\\protocol\\120\\fs_game\\\\g_competitive\\0\n'
            # An answer only getinfo gave: its ping is this round trip, not 0 ms.
            time.sleep(0.05)
        peer.sendto(reply, address)
    # A master with an end marker, and one without. Each list's last packet is late.
    masters = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(2)]
    def master(sock, last, end):
        for _ in range(2):
            _, address = sock.recvfrom(65535)
            head = b'\xff'*4 + b'getserversResponse\n\0'
            sock.sendto(head + b'\\\x7f\0\0' + bytes([last]) + b'\x71\x20' + end, address)
            threading.Timer(0.1, sock.sendto, (head + b'\\\x7f\0\0' + bytes([last + 1]) + b'\x71\x20', address)).start()
    for index, sock in enumerate(masters):
        sock.bind(('127.0.0.1', 0)); sock.settimeout(8)
        threading.Thread(target=master, args=(sock, 1 + index * 2, b'' if index else b'\\EOT\0\0\0'), daemon=True).start()
    thread = threading.Thread(target=answer, daemon=True); thread.start()
    subprocess.run([str(out/'LauncherNetworkTests'), str(port)] + [str(sock.getsockname()[1]) for sock in masters], check=True, timeout=20)
    thread.join(3)
    assert not thread.is_alive()
    for sock in masters: sock.close()
