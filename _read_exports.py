import struct

dll_path = "D:/others/PLSQL Developer 16/PlugIns/EzComponent.dll"

with open(dll_path, "rb") as f:
    data = f.read()

# PE header offset at 0x3C
pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
print(f"PE header at: 0x{pe_offset:X}")

# PE signature
sig = data[pe_offset:pe_offset+4]
print(f"Signature: {sig}")

# COFF header
coff = pe_offset + 4
machine = struct.unpack_from("<H", data, coff)[0]
num_sections = struct.unpack_from("<H", data, coff+2)[0]
opthdr_size = struct.unpack_from("<H", data, coff+16)[0]
print(f"Sections: {num_sections}, OptHdr size: {opthdr_size}")

# Optional header
opthdr = coff + 20
# Data directory entry for export
export_rva = struct.unpack_from("<I", data, opthdr + 96)[0]
export_size = struct.unpack_from("<I", data, opthdr + 100)[0]
print(f"Export dir RVA: 0x{export_rva:X}, size: 0x{export_size:X}")

# Get section headers
sections = []
sec_hdr = coff + 20 + opthdr_size
for i in range(num_sections):
    name = data[sec_hdr:sec_hdr+8].rstrip(b'\x00').decode('ascii', errors='replace')
    vsize = struct.unpack_from("<I", data, sec_hdr+8)[0]
    vaddr = struct.unpack_from("<I", data, sec_hdr+12)[0]
    raw_size = struct.unpack_from("<I", data, sec_hdr+16)[0]
    raw_ptr = struct.unpack_from("<I", data, sec_hdr+20)[0]
    sections.append((name, vaddr, vsize, raw_ptr, raw_size))
    sec_hdr += 40

# Convert RVA to file offset
def rva_to_offset(rva):
    for name, vaddr, vsize, raw_ptr, raw_size in sections:
        if vaddr <= rva < vaddr + vsize:
            return raw_ptr + (rva - vaddr)
    return None

# Parse export directory
exp_off = rva_to_offset(export_rva)
if exp_off:
    flags = struct.unpack_from("<I", data, exp_off)[0]
    timestamp = struct.unpack_from("<I", data, exp_off+4)[0]
    major = struct.unpack_from("<H", data, exp_off+8)[0]
    minor = struct.unpack_from("<H", data, exp_off+10)[0]
    name_rva = struct.unpack_from("<I", data, exp_off+12)[0]
    ordinal_base = struct.unpack_from("<I", data, exp_off+16)[0]
    num_funcs = struct.unpack_from("<I", data, exp_off+20)[0]
    num_names = struct.unpack_from("<I", data, exp_off+24)[0]
    addr_rva = struct.unpack_from("<I", data, exp_off+28)[0]
    name_ptr_rva = struct.unpack_from("<I", data, exp_off+32)[0]
    ordinal_rva = struct.unpack_from("<I", data, exp_off+36)[0]

    name_off = rva_to_offset(name_rva)
    dll_name = ""
    if name_off:
        dll_name = data[name_off:data.index(b'\x00', name_off)].decode('ascii', errors='replace')

    print(f"\nDLL Name: {dll_name}")
    print(f"Functions: {num_funcs}, Names: {num_names}")
    print()

    # Read function addresses
    addr_off = rva_to_offset(addr_rva)
    name_ptr_off = rva_to_offset(name_ptr_rva)
    ordinal_off = rva_to_offset(ordinal_rva)

    # Build name->ordinal mapping
    name_to_ord = {}
    if name_ptr_off and ordinal_off:
        for i in range(num_names):
            np_rva = struct.unpack_from("<I", data, name_ptr_off + i*4)[0]
            np_off = rva_to_offset(np_rva)
            if np_off:
                name_end = data.index(b'\x00', np_off)
                fname = data[np_off:name_end].decode('ascii', errors='replace')
                ordinal = struct.unpack_from("<H", data, ordinal_off + i*2)[0]
                name_to_ord[fname] = ordinal

    # Read function address table
    funcs = {}
    if addr_off:
        for i in range(num_funcs):
            addr = struct.unpack_from("<I", data, addr_off + i*4)[0]
            funcs[i + ordinal_base] = addr

    # Match names to ordinals
    print("Exported functions:")
    print("=" * 60)
    for fname, ordinal in sorted(name_to_ord.items(), key=lambda x: x[1]):
        addr = funcs.get(ordinal, 0)
        if addr and addr < 0x100000:  # Forwarder
            fwd_off = rva_to_offset(addr)
            if fwd_off:
                fwd = data[fwd_off:data.index(b'\x00', fwd_off)].decode('ascii', errors='replace')
                print(f"  [{ordinal:3d}] {fname:40s} -> {fwd}")
            else:
                print(f"  [{ordinal:3d}] {fname:40s} @ 0x{addr:X}")
        else:
            print(f"  [{ordinal:3d}] {fname}")

    # Check for forwarders and un-named entries
    unnamed_funcs = [(ord, addr) for ord, addr in funcs.items()
                     if ord not in [name_to_ord[n] for n in name_to_ord]]
    if unnamed_funcs:
        print(f"\nUnnamed functions ({len(unnamed_funcs)}):")
        for ord, addr in sorted(unnamed_funcs):
            print(f"  [{ord:3d}] @ 0x{addr:X}")
