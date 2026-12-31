"""tablice ustawien matryc aparatow z fabrycznych bibliotek libmmcamera_ginkgo_*.so -> plik dla sterownika w jadrze
Plik: "SREG", liczba tablic, dlugosci tablic, potem wpisy po 8 bajtow: adres (16 bitow), szerokosc w bajtach, 0, wartosc (32 bity)."""
import struct

START, TRYBY, KROK = 0x9f40, 0x5c0a4, 0x5dd0             # polozenie tablic wzgledem nazwy matrycy
# nazwa: (biblioteki od najpewniejszej, szerokosc rejestru, numery trybow, ile poczatkowych wpisow robi sam sterownik)
MATRYCE = {
    's5kgm1': (('s5kgm1_sunny_i', 's5kgm1_ofilm_ii'), 2, (0, 1), lambda t: next(i for i, w in enumerate(t) if w[0] == 0x6010) + 1),
    'ov13855': (('ov13855_sunny_ii', 'ov13855_ofilm_i'), 1, (0, 2), lambda t: int(t[0][0] == 0x0103)),
    'gc2375h': (('gc2375h_af_ofilm_ii', 'gc2375h_ofilm_ii'), 1, (), lambda t: 0),
    's5k4h7': (('s5k4h7_ofilm_iii',), 1, (0, 1), lambda t: int(t[0][0] == 0x0103)),
}


def dane(plik):
    """zawartosc sekcji .data biblioteki ELF32"""
    b = open(plik, 'rb').read(); assert b[:5] == b'\x7fELF\x01', plik + ': to nie ELF32'
    so, = struct.unpack_from('<I', b, 0x20); sz, n, st = struct.unpack_from('<3H', b, 0x2e)
    s = [struct.unpack_from('<10I', b, so + i * sz) for i in range(n)]
    for x in s:
        o = s[st][4] + x[0]
        if b[o:b.index(b'\0', o)] == b'.data': return b[x[4]:x[4] + x[5]]
    raise ValueError(plik + ': brak .data')


def tablica(d, o):
    t = []
    while len(t) < 3000:
        v, _ = struct.unpack_from('<2I', d, o); o += 8
        if not v: return t
        t.append((v & 0xffff, v >> 16))
    raise ValueError('tablica bez konca')


def tablice(plik, modul, nr, pomin):
    d = dane(plik); i = d.find(b'ginkgo_' + modul.encode())
    if i < 0: i = d.index(modul.split('_')[0].encode() + b'\0')              # np. gc2375h: sama nazwa matrycy
    d = d[i:]; t = tablica(d, START)
    return [t[pomin(t):], *(tablica(d, TRYBY + k * KROK) for k in nr)]


def zapisz(tab, szer, cel):
    b = b'SREG' + struct.pack('<%dI' % (1 + len(tab)), len(tab), *map(len, tab))
    open(cel, 'wb').write(b + b''.join(struct.pack('<HBBI', a, szer, 0, v) for t in tab for a, v in t))
