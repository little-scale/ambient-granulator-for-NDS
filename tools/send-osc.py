#!/usr/bin/env python3
"""Send one dependency-free OSC message to the DS granulator."""

import argparse
import socket
import struct
from typing import Optional


def osc_string(text: str) -> bytes:
    encoded = text.encode("utf-8") + b"\0"
    return encoded + b"\0" * ((-len(encoded)) % 4)


def build_message(address: str, raw_value: Optional[str]) -> bytes:
    if not address.startswith("/"):
        raise ValueError("OSC addresses must start with /")

    if raw_value is None:
        return osc_string(address) + osc_string(",")
    if raw_value.lower() in ("true", "on"):
        return osc_string(address) + osc_string(",T")
    if raw_value.lower() in ("false", "off"):
        return osc_string(address) + osc_string(",F")

    try:
        value = int(raw_value, 10)
        return osc_string(address) + osc_string(",i") + struct.pack(">i", value)
    except ValueError:
        value = float(raw_value)
        return osc_string(address) + osc_string(",f") + struct.pack(">f", value)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("host", help="IP shown on the DS upper screen")
    parser.add_argument("address", help="OSC address, such as /grain/pitch")
    parser.add_argument("value", nargs="?", help="integer, float, on, or off")
    parser.add_argument("--port", type=int, default=9000)
    args = parser.parse_args()

    packet = build_message(args.address, args.value)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.sendto(packet, (args.host, args.port))


if __name__ == "__main__":
    main()
