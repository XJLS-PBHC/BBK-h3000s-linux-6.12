"""Minimal newc/crc CPIO archive reader/writer used by Android ramdisks."""
import os, stat, sys

def read_entries(path_or_bytes):
    if isinstance(path_or_bytes, (bytes, bytearray)):
        data = bytes(path_or_bytes)
    else:
        with open(path_or_bytes, 'rb') as f:
            data = f.read()
    off = 0
    out = []
    while True:
        if data[off:off+6] not in (b'070701', b'070702'):
            # allow trailing garbage / padding
            nxt = data.find(b'070701', off)
            if nxt < 0:
                break
            off = nxt
        hdr = data[off:off+110]
        fields = [int(hdr[6+i*8:14+i*8], 16) for i in range(13)]
        (ino, mode, uid, gid, nlink, mtime, filesize,
         devmajor, devminor, rdevmajor, rdevminor, namesize, check) = fields
        name = data[off+110:off+110+namesize-1].decode('utf-8', 'replace')
        data_off = off + 110 + namesize
        data_off = (data_off + 3) & ~3
        body = data[data_off:data_off+filesize]
        off = (data_off + filesize + 3) & ~3
        out.append(dict(name=name, mode=mode, uid=uid, gid=gid, mtime=mtime,
                        size=filesize, data=body,
                        rdev=(rdevmajor, rdevminor)))
        if name == 'TRAILER!!!':
            break
    return out

def extract(archive, dest):
    entries = read_entries(archive)
    for e in entries:
        name = e['name'].lstrip('/')
        if name in ('', 'TRAILER!!!'):
            continue
        target = os.path.join(dest, *name.split('/'))
        mode = e['mode']
        if stat.S_ISDIR(mode):
            os.makedirs(target, exist_ok=True)
        elif stat.S_ISLNK(mode):
            os.makedirs(os.path.dirname(target), exist_ok=True)
            link = e['data'].decode('utf-8', 'replace')
            if os.path.lexists(target):
                os.remove(target)
            try:
                os.symlink(link, target)
            except OSError:
                open(target + '.symlink.txt', 'w').write(link)
        else:
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with open(target, 'wb') as f:
                f.write(e['data'])
    return entries

def write(entries, out_path):
    """entries: list of dicts name, mode, data(bytes), uid, gid, rdev."""
    buf = bytearray()
    ino = 1
    for e in entries:
        name = e['name']
        data = e.get('data') or b''
        mode = e.get('mode', 0o100644)
        nm = name.encode('utf-8') + b'\0'
        hdr = b'070701' + b''.join(b'%08X' % x for x in (
            ino, mode, e.get('uid', 0), e.get('gid', 0), e.get('nlink', 1),
            e.get('mtime', 0), len(data), 0, 0,
            e.get('rdev', (0, 0))[0], e.get('rdev', (0, 0))[1], len(nm), 0))
        buf += hdr + nm
        buf += b'\0' * ((4 - (len(hdr) + len(nm)) % 4) % 4)
        buf += data
        buf += b'\0' * ((4 - len(data) % 4) % 4)
        ino += 1
    nm = b'TRAILER!!!\0'
    hdr = b'070701' + b''.join(b'%08X' % x for x in (0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, len(nm), 0))
    buf += hdr + nm
    buf += b'\0' * ((4 - (len(hdr) + len(nm)) % 4) % 4)
    with open(out_path, 'wb') as f:
        f.write(buf)
    return len(buf)

if __name__ == '__main__':
    ents = read_entries(sys.argv[1])
    for e in ents:
        print('%o %8d %s' % (e['mode'], e['size'], e['name']))
