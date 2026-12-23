#!/usr/bin/env python
# coding: utf-8
"""WeeWX input driver for the RP2350 Feather-Davis UDP receiver.

The Pico sends small, CRC-protected UDP datagrams containing the original
Davis packet bytes. This driver reuses RtldavisDriver's packet decoder so wind,
rain, temperature, humidity, and unit handling stay identical to the existing
installation.

Configuration example::

    [Station]
        station_type = DavisUdp

    [DavisUdp]
        driver = user.davisudp
        bind = 0.0.0.0
        port = 9753
        iss_channel = 3
        rain_bucket_type = 0

No serial adapter, rtldavis process, or MQTT broker is required.
"""
from __future__ import absolute_import, print_function

import logging
import math
import socket
import struct

import weewx
import weewx.drivers
import weewx.engine
from weeutil.weeutil import tobool

from user.rtldavis import RtldavisDriver


DRIVER_NAME = 'DavisUdp'
DRIVER_VERSION = '1.0'
log = logging.getLogger(__name__)

# Wire format shared with Feather-Davis-PIO/pico2w/udp_protocol.h.
MAGIC = 0xD6
VERSION = 1
TYPE_DAVIS = 1
TYPE_BME280 = 2
HEADER_SIZE = 8
DAVIS_PAYLOAD_SIZE = 22
BME_PAYLOAD_SIZE = 12


class ProtocolError(ValueError):
    """A malformed or failing-CRC UDP datagram."""


def crc16_ccitt(data, crc=0):
    """CRC-16/CCITT used by both the radio and the UDP frame header."""
    for value in bytearray(data):
        crc ^= value << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def valid_davis_crc(packet):
    """Check normal Davis CRC, including the optional repeater CRC variant."""
    if len(packet) not in (8, 10):
        return False
    received = (packet[6] << 8) | packet[7]
    calculated = crc16_ccitt(packet[:6])
    if calculated != received and len(packet) == 10:
        calculated = crc16_ccitt(packet[8:10], calculated)
    return received != 0 and calculated == received


def decode_datagram(datagram):
    """Return a validated message dictionary, or raise ProtocolError.

    Davis messages contain ``packet`` (10 bytes), signed ``rssi`` dBm,
    ``packets`` and ``lost`` counters, and the radio ``channel``. BME280
    messages contain temperature C, humidity percent, and pressure hPa.
    """
    if len(datagram) < HEADER_SIZE:
        raise ProtocolError('datagram shorter than header')
    if datagram[0] != MAGIC or datagram[1] != VERSION:
        raise ProtocolError('bad magic or protocol version')

    payload_size = datagram[4]
    if len(datagram) != HEADER_SIZE + payload_size:
        raise ProtocolError('payload length does not match datagram')
    received_crc = struct.unpack_from('<H', datagram, 6)[0]
    calculated_crc = crc16_ccitt(datagram[:6] + datagram[HEADER_SIZE:])
    if received_crc != calculated_crc:
        raise ProtocolError('UDP header CRC mismatch')

    message_type = datagram[2]
    payload = datagram[HEADER_SIZE:]
    sequence = datagram[5]
    if message_type == TYPE_DAVIS:
        if payload_size != DAVIS_PAYLOAD_SIZE:
            raise ProtocolError('invalid Davis payload length')
        packet = payload[:10]
        if not valid_davis_crc(packet):
            raise ProtocolError('Davis packet CRC mismatch')
        return {
            'kind': 'davis',
            'sequence': sequence,
            'flags': datagram[3],
            'packet': packet,
            'rssi': struct.unpack_from('<h', payload, 10)[0],
            'packets': struct.unpack_from('<I', payload, 12)[0],
            'lost': struct.unpack_from('<I', payload, 16)[0],
            'channel': payload[20],
        }
    if message_type == TYPE_BME280:
        if payload_size != BME_PAYLOAD_SIZE:
            raise ProtocolError('invalid BME280 payload length')
        temperature, humidity, pressure = struct.unpack('<fff', payload)
        if not all(math.isfinite(value) for value in (temperature, humidity, pressure)):
            raise ProtocolError('non-finite BME280 value')
        return {
            'kind': 'bme280',
            'sequence': sequence,
            'temperature': temperature,
            'humidity': humidity,
            'pressure': pressure,
        }
    raise ProtocolError('unknown message type %s' % message_type)


def loader(config_dict, engine):
    return DavisUdpDriver(engine, config_dict)


class DavisUdpConfigurationEditor(weewx.drivers.AbstractConfEditor):
    @property
    def default_stanza(self):
        return """
[DavisUdp]
    driver = user.davisudp
    bind = 0.0.0.0
    port = 9753
    iss_channel = 3
    anemometer_channel = 0
    leaf_soil_channel = 0
    temp_hum_1_channel = 0
    temp_hum_2_channel = 0
    rain_bucket_type = 0
"""


def confeditor_loader():
    return DavisUdpConfigurationEditor()


class DavisUdpDriver(RtldavisDriver):
    """UDP console using the existing Rtldavis packet conversion routines."""

    def __init__(self, engine, config_dict):
        if engine:
            weewx.engine.StdService.__init__(self, engine, config_dict)
        stn_dict = config_dict.get(DRIVER_NAME, {})

        # These are the attributes used by RtldavisDriver.parse_raw() and
        # _data_to_packet(). We intentionally do not call its process-based
        # __init__, since this driver owns a UDP socket instead of a command.
        self.channels = {
            'iss': int(stn_dict.get('iss_channel', 1)),
            'anemometer': int(stn_dict.get('anemometer_channel', 0)),
            'leaf_soil': int(stn_dict.get('leaf_soil_channel', 0)),
            'temp_hum_1': int(stn_dict.get('temp_hum_1_channel', 0)),
            'temp_hum_2': int(stn_dict.get('temp_hum_2_channel', 0)),
        }
        self.channels['wind_channel'] = (self.channels['anemometer'] or
                                         self.channels['iss'])
        self._active_channels = set(
            channel for channel in self.channels.values() if channel
        )

        bucket_type = int(stn_dict.get('rain_bucket_type', 1))
        if bucket_type not in (0, 1):
            raise ValueError('unsupported rain bucket type %s' % bucket_type)
        self.rain_per_tip = 0.254 if bucket_type == 0 else 0.2
        self.last_rain_count = None
        self.last_hum = None
        self._log_humidity_raw = tobool(stn_dict.get('log_humidity_raw', False))
        self.sensor_map = dict(self.DEFAULT_SENSOR_MAP)
        self.sensor_map.update(stn_dict.get('sensor_map', {}))

        self._last_signature = None
        self._last_signal1 = None
        self._last_signal2 = None
        self._running = True

        bind = stn_dict.get('bind', '0.0.0.0')
        port = int(stn_dict.get('port', 9753))
        if not 1 <= port <= 65535:
            raise ValueError('invalid UDP port %s' % port)
        self._socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self._socket.bind((bind, port))
        self._socket.settimeout(1.0)
        log.info('%s listening for Davis UDP on %s:%s', DRIVER_NAME, bind, port)

    @property
    def hardware_name(self):
        return DRIVER_NAME

    def closePort(self):
        self._running = False
        try:
            self._socket.close()
        except OSError:
            pass

    def _davis_packet(self, message):
        raw = message['packet']
        channel = (raw[0] & 0x07) + 1
        if channel not in self._active_channels:
            log.debug('ignoring unconfigured Davis channel %s', channel)
            return None

        # A repeated datagram must not produce a second rain delta or a second
        # archive/loop observation. Sequence numbers make this safe even when
        # two different packet types have identical weather bytes.
        signature = (message['kind'], message['sequence'], raw)
        if signature == self._last_signature:
            return None
        self._last_signature = signature

        total = message['packets'] + message['lost']
        self._last_signal1 = (100.0 * message['packets'] / total) if total else None
        self._last_signal2 = float(message['rssi'])

        try:
            # RtldavisDriver.parse_raw() expects the eight-byte ISS packet;
            # bytes 8 and 9 are only needed for repeater CRC validation above.
            data = RtldavisDriver.parse_raw(self, bytearray(raw[:8]))
            packet = RtldavisDriver._data_to_packet(self, data)
        except Exception as error:
            # A valid CRC does not guarantee that all optional sensor fields
            # are present or sane. Keep one unusual packet from stopping WeeWX.
            log.warning('could not decode Davis packet %s: %s', raw.hex(), error)
            return None
        if packet is not None:
            if self._last_signal1 is not None:
                packet['signal1'] = self._last_signal1
            packet['signal2'] = self._last_signal2
        return packet

    def _bme_packet(self, message):
        signature = (message['kind'], message['sequence'])
        if signature == self._last_signature:
            return None
        self._last_signature = signature
        data = {
            'selfMapped': 1,
            'extraTemp1': message['temperature'],
            'extraHumid1': message['humidity'],
            'pressure': message['pressure'],
        }
        if self._last_signal1 is not None:
            data['signal1'] = self._last_signal1
        if self._last_signal2 is not None:
            data['signal2'] = self._last_signal2
        return RtldavisDriver._data_to_packet(self, data)

    def genLoopPackets(self):
        while self._running:
            try:
                datagram, address = self._socket.recvfrom(4096)
            except socket.timeout:
                continue
            except OSError as error:
                if not self._running:
                    break
                raise weewx.WeeWxIOError('Davis UDP receive failed: %s' % error)

            try:
                message = decode_datagram(datagram)
            except ProtocolError as error:
                log.warning('discarding invalid Davis UDP datagram from %s: %s',
                            address, error)
                continue

            if message['kind'] == 'davis':
                packet = self._davis_packet(message)
            else:
                packet = self._bme_packet(message)
            if packet is not None:
                yield packet

        log.info('%s UDP listener stopped', DRIVER_NAME)
