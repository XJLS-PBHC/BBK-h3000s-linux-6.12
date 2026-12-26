"""Android boot image (header v0/v1/v2) parser + MTK wrapper handling."""
import struct, sys, os

def parse(path, verbose=True):
    with open(path, 'rb') as f:
        data = f.read(4096)
    info = {'path': path, 'size': os.path.getsize(path)}
    # MTK images may prepend a 512-byte header "ANDROID!" magic then boot img
    off = 0
    if data[:8] == b'ANDROID!':
        base = 0
    elif data[512:520] == b'ANDROID!':
        base = 512
        info['mtk_header'] = data[:512]
    else:
        base = None
    if base is None:
        # search first 64KB for ANDROID! magic
        with open(path, 'rb') as f:
            head = f.read(65536)
        idx = head.find(b'ANDROID!')
        if idx < 0:
            raise SystemExit('no ANDROID! magic in %s' % path)
        base = idx
        info['magic_offset'] = idx
    with open(path, 'rb') as f:
        f.seek(base)
        hdr = f.read(1632)
    (magic, kernel_size, kernel_addr, ramdisk_size, ramdisk_addr,
     second_size, second_addr, tags_addr, page_size, dt_size,
     unused, name, cmdline, id_, extra_cmdline) = struct.unpack('<8s10I16s512s32s1024s', hdr)
    info.update(dict(magic=magic.decode('latin1'), kernel_size=kernel_size,
                     kernel_addr=hex(kernel_addr), ramdisk_size=ramdisk_size,
                     ramdisk_addr=hex(ramdisk_addr), second_size=second_size,
                     second_addr=hex(second_addr), tags_addr=hex(tags_addr),
                     page_size=page_size, dt_size=dt_size,
                     name=name.rstrip(b'\0').decode('latin1'),
                     cmdline=cmdline.rstrip(b'\0').decode('latin1'),
                     extra_cmdline=extra_cmdline.rstrip(b'\0').decode('latin1')))
    ps = page_size
    def pages(n):
        return (n + ps - 1) // ps * ps
    info['kernel_off'] = base + ps
    info['ramdisk_off'] = info['kernel_off'] + pages(kernel_size)
    info['second_off'] = info['ramdisk_off'] + pages(ramdisk_size)
    info['dt_off'] = info['second_off'] + pages(second_size)
    info['tail_off'] = info['dt_off'] + pages(dt_size)
    info['tail_size'] = info['size'] - info['tail_off']
    return info

if __name__ == '__main__':
    for p in sys.argv[1:]:
        i = parse(p)
        print('==', p)
        for k, v in i.items():
            if k in ('cmdline', 'extra_cmdline') and isinstance(v, str) and v:
                print(' %-14s %s' % (k, v))
            elif k not in ('cmdline', 'extra_cmdline'):
                print(' %-14s %s' % (k, v))
