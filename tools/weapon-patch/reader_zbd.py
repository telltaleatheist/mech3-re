"""MechWarrior 3's reader.zbd (the archive of .zrd files) and the .zrd files in it, read and written: web/reader-zbd.js
in Python, held to it by test_vehicle_edit.py. An unchanged file goes back byte for byte."""
import json
import struct

ENTRY = 148  # a table entry: start, length, name (64), flags, comment (64), file time (8)
INT, FLOAT, STRING, LIST = 1, 2, 3, 4


class ReaderError(Exception):
    pass


def read_archive(b):
    """{'entries': [{'name', 'data', 'table'}], 'gap'}, or a ReaderError."""
    if len(b) < 8:
        raise ReaderError('This isn\'t a reader.zbd: it\'s too short.')
    version, count = struct.unpack_from('<II', b, len(b) - 8)
    if version != 1:
        raise ReaderError('This isn\'t a MechWarrior 3 reader.zbd (its last bytes aren\'t the archive\'s version, 1).')
    table = len(b) - 8 - count * ENTRY
    if table < 0:
        raise ReaderError(f'This isn\'t a reader.zbd: it says it holds {count} files, more than fit in it.')
    entries, at = [], 0
    for i in range(count):
        e = table + i * ENTRY
        start, n = struct.unpack_from('<II', b, e)
        if start != at or n == 0 or start + n > table:
            raise ReaderError(f'This isn\'t a reader.zbd that unzbd reads: file {i + 1} of {count} isn\'t where the '
                              'list says.')
        name = b[e + 8:e + 72].split(b'\0')[0].decode('latin-1')
        entries.append({'name': name, 'data': b[start:start + n], 'table': b[e:e + ENTRY]})
        at = start + n
    return {'entries': entries, 'gap': b[at:table]}


def write_archive(a):
    out, table, start = [e['data'] for e in a['entries']], [], 0
    for e in a['entries']:
        table.append(struct.pack('<II', start, len(e['data'])) + e['table'][8:])
        start += len(e['data'])
    return b''.join(out + [a['gap']] + table + [struct.pack('<II', 1, len(a['entries']))])


def read_zrd(b):
    """The file's value: [INT, n], [FLOAT, x], [STRING, text] or [LIST, [values]]."""
    at = 0

    def u32():
        nonlocal at
        if at + 4 > len(b):
            raise ReaderError(f'the file ends in the middle of a value (at byte {at})')
        v, = struct.unpack_from('<I', b, at)
        at += 4
        return v

    def value():
        nonlocal at
        where, t = at, u32()
        if t == INT:
            return [INT, struct.unpack('<i', struct.pack('<I', u32()))[0]]
        if t == FLOAT:
            return [FLOAT, struct.unpack('<f', struct.pack('<I', u32()))[0]]
        if t == STRING:
            n = u32()
            if at + n > len(b):
                raise ReaderError(f'the file ends in the middle of a value (at byte {at})')
            at += n
            return [STRING, b[at - n:at].decode('ascii')]
        if t == LIST:
            c = u32()
            if c == 0:
                raise ReaderError(f'a list at byte {where} has a count of 0')
            return [LIST, [value() for _ in range(c - 1)]]
        raise ReaderError(f'byte {where} holds {t} where a value\'s type (1 to 4) goes')

    v = value()
    if at != len(b):
        raise ReaderError(f'there are {len(b) - at} bytes after its last value')
    return v


def write_zrd(v):
    t, x = v
    if t == INT:
        return struct.pack('<Ii', INT, x)
    if t == FLOAT:
        return struct.pack('<If', FLOAT, x)
    if t == STRING:
        return struct.pack('<II', STRING, len(x)) + x.encode('ascii')
    return struct.pack('<II', LIST, len(x) + 1) + b''.join(write_zrd(i) for i in x)


def zrd_json(v, ind=''):
    """The JSON text unzbd writes for a .zrd's value."""
    if v[0] != LIST:
        return json.dumps(v[1])
    if not v[1]:
        return 'null'
    inner = ind + '  '
    return '[\n' + ',\n'.join(inner + zrd_json(x, inner) for x in v[1]) + '\n' + ind + ']'
