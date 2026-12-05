"""The plugin ID by which Bazaar knows a DLL, read from the file without running it, by Bazaar's own rules
(host/CivHostImage.cpp and host/CivHostDescription.cpp)."""

import os
import struct

VERSION = "CivPluginApiVersion"
DESCRIPTION = "CivPluginDescription"
# The longest description that Bazaar reads, CIV_IMAGE_TEXT_LIMIT in host/CivHostImage.h.
DESCRIPTION_LIMIT = 65535


def exports(data):
    """Each named export's place in the file, for a 32-bit DLL. Anything else raises ValueError or struct.error."""
    (header,) = struct.unpack_from("<I", data, 0x3C)
    if data[header : header + 4] != b"PE\0\0":
        raise ValueError("no PE header")
    (section_count,) = struct.unpack_from("<H", data, header + 6)
    (optional_size,) = struct.unpack_from("<H", data, header + 20)
    optional = header + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        raise ValueError("not a 32-bit DLL")
    sections = []
    for i in range(section_count):
        virtual_size, address, stored_size, start = struct.unpack_from(
            "<IIII", data, optional + optional_size + 40 * i + 8
        )
        sections.append((address, max(virtual_size, stored_size), start))

    def place(address):
        for first, size, start in sections:
            if first <= address < first + size:
                return start + address - first
        raise ValueError("no section holds address %d" % address)

    (table_address,) = struct.unpack_from("<I", data, optional + 96)
    if not table_address:
        return {}
    table = place(table_address)
    name_count, functions, names, ordinals = struct.unpack_from("<IIII", data, table + 24)
    if not name_count:
        return {}
    functions, names, ordinals = place(functions), place(names), place(ordinals)
    found = {}
    for i in range(name_count):
        start = place(struct.unpack_from("<I", data, names + 4 * i)[0])
        name = data[start : data.index(b"\0", start)].decode("ascii", "replace")
        (ordinal,) = struct.unpack_from("<H", data, ordinals + 2 * i)
        found[name] = place(struct.unpack_from("<I", data, functions + 4 * ordinal)[0])
    return found


def description_id(text):
    """The description's plugin ID, or None when Bazaar cannot read the description."""
    seen = {}
    for line in text.split("\n"):
        if not line:
            continue
        fields = line.split("\t")
        if len(fields) < 2:
            return None
        if fields[0] in ("depends", "conflicts"):
            if len(fields) != 3 or not fields[2]:
                return None
            continue
        if fields[0] == "event":
            if len(fields) != 2 or not fields[1]:
                return None
            continue
        if fields[0] not in ("id", "name", "version"):
            continue
        if fields[0] in seen or len(fields) != 2 or (not fields[1] and fields[0] != "version"):
            return None
        seen[fields[0]] = fields[1]
    return seen["id"] if len(seen) == 3 else None


def plugin_id(path):
    """The plugin ID in the DLL's description, its file name when Bazaar cannot read one, or None when the DLL holds no
    plugin API version and so is not a plugin."""
    with open(path, "rb") as f:
        data = f.read()
    try:
        found = exports(data)
    except (ValueError, struct.error):
        return None
    if VERSION not in found:
        return None
    start = found.get(DESCRIPTION)
    if start is not None:
        end = data.find(b"\0", start)
        if 0 <= end - start <= DESCRIPTION_LIMIT:
            described = description_id(data[start:end].decode("utf-8", "replace"))
            if described is not None:
                return described
    return os.path.basename(path)
