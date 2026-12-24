"""Inspeciona headers de .pak (UE4/5 PakFile) e .utoc (IoStore TOC) do jogo.
Uso: python tools/pak_inspect.py <arquivo.pak|.utoc> [...]
Nunca le o arquivo inteiro: so o footer do .pak e o header do .utoc.
"""
import struct
import sys
import os

PAK_MAGIC = 0x5A6F12E1
UTOC_MAGIC = b"-==--==--==--==-"


def inspect_pak(path):
    size = os.path.getsize(path)
    with open(path, "rb") as f:
        # Footer pode ter tamanhos diferentes conforme versao; procura o magic nos ultimos 1 KiB
        f.seek(max(0, size - 1024))
        tail = f.read()
    pos = tail.rfind(struct.pack("<I", PAK_MAGIC))
    if pos < 0:
        print("  magic do pak nao encontrado no footer")
        return
    # Layout (v8+): [EncKeyGuid 16][bEncryptedIndex 1] Magic Version IndexOffset IndexSize Hash[20] ...
    footer_off = size - len(tail) + pos
    magic, ver, idx_off, idx_size = struct.unpack_from("<IIqq", tail, pos)
    sha = tail[pos + 24:pos + 44]
    guid = tail[pos - 17:pos - 1]
    enc_idx = tail[pos - 1]
    print(f"  footer magic @ {footer_off:#x} (fim - {size - footer_off})")
    print(f"  version={ver} index_off={idx_off:#x} index_size={idx_size}")
    print(f"  enc_key_guid={guid.hex()} encrypted_index={enc_idx}")
    print(f"  index_sha1={sha.hex()}")
    rest = tail[pos + 44:]
    names = [rest[i:i + 32].split(b"\0")[0].decode("ascii", "replace") for i in range(0, len(rest), 32)]
    print(f"  compression methods: {[n for n in names if n]}")
    if not enc_idx and 0 < idx_size < 64 * 1024 * 1024:
        with open(path, "rb") as f:
            f.seek(idx_off)
            head = f.read(min(idx_size, 256))
        # MountPoint FString
        n = struct.unpack_from("<i", head, 0)[0]
        if 0 < n < 200:
            mp = head[4:4 + n - 1].decode("ascii", "replace")
            cnt = struct.unpack_from("<i", head, 4 + n)[0]
            print(f"  mount_point='{mp}' entries={cnt}")
        else:
            print(f"  index head: {head[:64].hex()}")


def inspect_utoc(path):
    with open(path, "rb") as f:
        h = f.read(144)
    if h[:16] != UTOC_MAGIC:
        print("  magic utoc invalido")
        return
    ver = h[16]
    hdr_size, entry_count, cblock_count, cblock_entry_size = struct.unpack_from("<IIII", h, 20)
    cmeth_count, cmeth_len, cblock_size, dir_idx_size, part_count = struct.unpack_from("<IIIII", h, 36)
    container_id, = struct.unpack_from("<Q", h, 56)
    enc_guid = h[64:80]
    flags = h[80]
    print(f"  version={ver} header_size={hdr_size} entries={entry_count}")
    print(f"  compressed_blocks={cblock_count} block_entry_size={cblock_entry_size} block_size={cblock_size}")
    print(f"  compression_methods={cmeth_count} name_len={cmeth_len} dir_index_size={dir_idx_size} partitions={part_count}")
    print(f"  container_id={container_id:#x} enc_key_guid={enc_guid.hex()}")
    fl = []
    for bit, name in [(1, "Compressed"), (2, "Encrypted"), (4, "Signed"), (8, "Indexed"), (16, "OnDemand")]:
        if flags & bit:
            fl.append(name)
    print(f"  flags={flags:#x} {fl}")
    # nomes dos metodos de compressao ficam apos: header + chunkIds(12*n) + offlen(10*n) + [perfect hash] + blocks
    # (so imprime se cair facil; detalhamento vem em utoc_inspect.py)


def main():
    for p in sys.argv[1:]:
        print(p)
        if p.lower().endswith(".pak"):
            inspect_pak(p)
        elif p.lower().endswith(".utoc"):
            inspect_utoc(p)


if __name__ == "__main__":
    main()
