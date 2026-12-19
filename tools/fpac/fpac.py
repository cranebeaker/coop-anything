#!/usr/bin/env python3
"""Read-only lister/extractor for FPAC (.pac) archives of Trails in the Sky 1st Chapter (Steam build 26315989).

Layout, derived from hex dumps (not an official spec):
  header (16 bytes): b"FPAC", u32 file_count, u32 header_size (= offset of first data byte), u32 version (1)
  table  (file_count * 32 bytes), each little-endian u64 x4:
      id_or_hash, name_offset, size, data_offset
  names: NUL-terminated paths, at the offsets given by name_offset
Data is stored as-is in script_en/table_en (files start with "#scp"); other archives may wrap data
in another container (asset_common_font starts with "FCV"), which this tool does not decode.

usage: python3 -I fpac.py list <archive.pac>
       python3 -I fpac.py extract <archive.pac> <new-empty-output-dir> [name-prefix]
"""
import os, struct, sys

def read_index(f):
    head = f.read(16)
    magic, count, hsize, ver = struct.unpack("<4sIII", head)
    if magic != b"FPAC":
        raise SystemExit("not an FPAC file")
    f.seek(0)
    blob = f.read(hsize)
    out = []
    for i in range(count):
        ident, noff, size, doff = struct.unpack_from("<4Q", blob, 16 + 32 * i)
        end = blob.index(b"\0", noff)
        out.append((blob[noff:end].decode("utf-8"), ident, size, doff))
    return ver, out

def safe(root, name):
    p = os.path.normpath(os.path.join(root, name))
    if os.path.isabs(name) or not p.startswith(os.path.abspath(root) + os.sep):
        raise SystemExit("unsafe path in archive: %r" % name)
    return p

def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ("list", "extract"):
        raise SystemExit(__doc__)
    with open(sys.argv[2], "rb") as f:
        ver, ents = read_index(f)
        size_total = os.fstat(f.fileno()).st_size
        for n, _, sz, off in ents:
            if off + sz > size_total:
                raise SystemExit("entry outside file: " + n)
        if sys.argv[1] == "list":
            print("version", ver, "files", len(ents))
            for n, ident, sz, off in ents:
                print("%10d %10d  %s" % (off, sz, n))
            return
        root = os.path.abspath(sys.argv[3])
        if os.path.exists(root) and os.listdir(root):
            raise SystemExit("output dir must be new or empty")
        prefix = sys.argv[4] if len(sys.argv) > 4 else ""
        c = 0
        for n, _, sz, off in ents:
            if not n.startswith(prefix):
                continue
            dest = safe(root, n)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            f.seek(off)
            with open(dest, "wb") as o:
                o.write(f.read(sz))
            c += 1
        print("extracted", c)

if __name__ == "__main__":
    main()
