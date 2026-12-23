#!/usr/bin/env python3
"""Unit tests for the RP2350 Davis UDP input driver.

Run from the repository root with:
    python3 weewx-2/examples/tests/test_davisudp.py
"""
import os
import socket
import struct
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
BIN = os.path.join(ROOT, 'bin')
SITE = os.path.join(ROOT, 'lib', 'python3.9', 'site-packages')
# The virtualenv contains the dependencies used by the WeeWX 4.10 tree. Put
# site-packages first so its six 1.16 is used with newer host Python versions.
sys.path.insert(0, BIN)
sys.path.insert(0, SITE)

from user import davisudp as udp


def make_frame(message_type, payload, sequence=1, flags=0):
    header = bytearray([udp.MAGIC, udp.VERSION, message_type, flags,
                        len(payload), sequence])
    crc = udp.crc16_ccitt(bytes(header) + payload)
    return bytes(header) + struct.pack('<H', crc) + payload


def davis_frame(raw, sequence=1, rssi=-56, packets=10, lost=1):
    payload = raw + struct.pack('<hII', rssi, packets, lost) + b'\0\0'
    return make_frame(udp.TYPE_DAVIS, payload, sequence)


class DavisUdpTests(unittest.TestCase):
    def test_davis_crc_accepts_eight_and_ten_byte_packets(self):
        raw = bytes.fromhex('400000124500B52A')
        self.assertTrue(udp.valid_davis_crc(raw))
        self.assertTrue(udp.valid_davis_crc(raw + b'\0\0'))
        damaged = bytearray(raw)
        damaged[3] ^= 1
        self.assertFalse(udp.valid_davis_crc(bytes(damaged)))

        # Normal CRC is deliberately wrong; bytes 8..9 complete the repeater
        # CRC to the received value 0x1234.
        repeater = bytes.fromhex('40000012450012347dcd')
        self.assertNotEqual(udp.crc16_ccitt(repeater[:6]),
                            (repeater[6] << 8) | repeater[7])
        self.assertTrue(udp.valid_davis_crc(repeater))

    def test_davis_frame_and_existing_decoder(self):
        raw = bytes.fromhex('400000124500B52A') + b'\0\0'
        message = udp.decode_datagram(davis_frame(raw))
        self.assertEqual(message['rssi'], -56)
        self.assertEqual(message['packets'], 10)
        self.assertEqual(message['lost'], 1)

        # Reserve an ephemeral port for the real socket-owning driver.
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
        probe.close()
        driver = udp.DavisUdpDriver(None, {'DavisUdp': {
            'bind': '127.0.0.1', 'port': port, 'iss_channel': 1,
            'rain_bucket_type': 0,
        }})
        try:
            packet = driver._davis_packet(message)
            self.assertAlmostEqual(packet['UV'], 1.46)
            self.assertEqual(packet['signal2'], -56.0)
            self.assertAlmostEqual(packet['signal1'], 100.0 * 10 / 11)
            self.assertIsNone(driver._davis_packet(message))
        finally:
            driver.closePort()

    def test_bme_frame_and_bad_crc(self):
        payload = struct.pack('<fff', 21.5, 45.25, 1013.25)
        message = udp.decode_datagram(make_frame(udp.TYPE_BME280, payload, 9))
        self.assertEqual(message['kind'], 'bme280')
        self.assertAlmostEqual(message['temperature'], 21.5, places=4)
        self.assertAlmostEqual(message['pressure'], 1013.25, places=3)

        damaged = bytearray(make_frame(udp.TYPE_BME280, payload, 9))
        damaged[-1] ^= 1
        with self.assertRaises(udp.ProtocolError):
            udp.decode_datagram(bytes(damaged))

    def test_udp_socket_delivers_packet(self):
        raw = bytes.fromhex('400000124500B52A') + b'\0\0'
        frame = davis_frame(raw)
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
        probe.close()
        driver = udp.DavisUdpDriver(None, {'DavisUdp': {
            'bind': '127.0.0.1', 'port': port, 'iss_channel': 1,
        }})
        sender = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            sender.sendto(frame, ('127.0.0.1', port))
            packets = driver.genLoopPackets()
            packet = next(packets)
            self.assertAlmostEqual(packet['UV'], 1.46)
            packets.close()
        finally:
            sender.close()
            driver.closePort()


if __name__ == '__main__':
    unittest.main()
