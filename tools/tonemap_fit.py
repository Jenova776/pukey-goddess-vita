"""Curva de tom da UE 5 (FilmToneMap, padroes Slope 0,88 / Toe 0,55 / Shoulder 0,26 / WhiteClip 0,04 + sRGB) para cinzas,
ajustada por uma racional em sqrt(x) barata para o shader: y = s(a s + b) / (s(c s + d) + e)."""
import numpy as np
def film(x, S=.88, T=.55, Sh=.26, B=0., W=.04):
    lc = np.log10(np.maximum(x, 1e-10))
    ts, ss = 1 + B - T, 1 + W - Sh
    tm = (1 - T - .18) / S - .733 if T > .8 else np.log10(.18) - .5 * np.log((.18 + B) / ts / (2 - (.18 + B) / ts)) * (ts / S)
    sm = (1 - T) / S - tm
    shm = Sh / S - sm
    st = S * (lc + sm)
    toe = -B + 2 * ts / (1 + np.exp(-2 * S / ts * (lc - tm)))
    sho = 1 + W - 2 * ss / (1 + np.exp(2 * S / ss * (lc - shm)))
    toe = np.where(lc < tm, toe, st); sho = np.where(lc > shm, sho, st)
    t = np.clip((lc - tm) / (shm - tm), 0, 1)
    if shm < tm: t = 1 - t
    t = (3 - 2 * t) * t * t
    return np.clip(toe + (sho - toe) * t, 0, 1)
srgb = lambda v: np.where(v <= .0031308, 12.92 * v, 1.055 * np.maximum(v, 1e-9) ** (1 / 2.4) - .055)
if __name__ == '__main__':
    x = np.geomspace(1e-4, 16, 600); y = srgb(film(x)); s = np.sqrt(x)
    w = np.ones_like(x)
    for _ in range(40):   # minimos quadrados reponderados, a = K c ; e = 1
        A = np.stack([s * s, s, -y * s * s, -y * s], 1)
        p = np.linalg.lstsq(A * w[:, None], y * w, rcond=None)[0]
        w = 1 / np.abs(p[2] * s * s + p[3] * s + 1)
    f = (p[0] * s * s + p[1] * s) / (p[2] * s * s + p[3] * s + 1)
    print('a b c d (e=1):', p, 'erro max', np.abs(f - y).max(), 'medio', np.abs(f - y).mean())
    for v in (.001, .01, .05, .18, .5, 1, 4): print(v, float(srgb(film(np.array([v])))[0]), float(np.interp(v, x, f)))
