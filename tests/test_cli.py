import subprocess
import sys
import tempfile
from pathlib import Path

exe = Path(sys.argv[1]).resolve()
def run(code, *args):
    result = subprocess.run([exe, *args], capture_output=True)
    assert result.returncode == code, result
    return result.stdout

def sample(unit=0, pad=255):
    data = bytearray(32768)
    data[18] = unit
    for offset, value in [(32,16384),(44,4096),(48,20480),(60,4096),(128,len(data)),(132,16384)]:
        data[offset:offset+4] = value.to_bytes(4,'little')
    crc = 65535
    for b in data[:350]:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ (40961 if crc & 1 else 0)
    data[350:352] = crc.to_bytes(2,'little')
    return data + bytes(range(136)) + bytes([pad])*(2**21-32768-136)

with tempfile.TemporaryDirectory() as d:
    p = Path(d)/'test game.nds'
    out = p.with_suffix('.trimmed.nds')
    for pad in [0,255]:
        data = sample(pad=pad)
        p.write_bytes(data)
        for flag in ('-n', '--dry-run'):
            assert b'would save 2.1 MB (2063872 bytes)' in run(0,flag,p)
            assert not out.exists()
        assert b'saved 2.1 MB (2063872 bytes)' in run(0,p)
        assert out.read_bytes()==data[:33280] and p.read_bytes()==data
        assert b'no savings' in run(0,out)
        out.write_bytes(b'existing')
        run(1,p)
        assert out.read_bytes()==b'existing'
        out.unlink()
    tagged = p.with_name('test game (T).nds')
    run(0, '-n', '--suffix', ' (T)', p)
    assert not tagged.exists()
    run(0, '-s', ' (T)', p)
    assert tagged.read_bytes() == data[:33280] and not out.exists()
    run(1, '--suffix', ' (T)', p)
    run(0, '--suffix', '(T)', p)
    assert p.with_name('test game(T).nds').read_bytes() == data[:33280]
    run(2, p, '-s')
    for bad in ('', '../file', 'a:b', r'a\b'):
        run(2, '--suffix', bad, p)
    for unit in (2,3):
        for total in (0, 0x110000):
            data = sample(unit)
            data[512:4096] = bytes(3584)
            def field(offset, value):
                data[offset:offset+4] = value.to_bytes(4,'little')
            field(0x210,total)
            field(0x1c0,0x103000)
            field(0x1cc,0x1000)
            field(0x1d0,0x104000)
            field(0x1dc,0x1000)
            field(0x1f8,0x105000)
            field(0x1fc,0x1000)
            data[0x103000:0x105000] = bytes(8192)
            p.write_bytes(data)
            run(0,'-n',p)
            assert not out.exists()
            run(0,p)
            assert out.read_bytes()==data[:(total or 0x106000)+512]
            assert p.read_bytes()==data
            out.unlink()
            for bad in (0x1000,0x105000,len(data)+1):
                field(0x210,bad)
                p.write_bytes(data)
                run(1,p)
                assert not out.exists()
    for invalid in [sample(2),sample(3),b'short',bytes(512),sample()[:-1]+b'X']:
        p.write_bytes(invalid)
        run(1,p)
        assert not out.exists()
print('Passed')
