"""Curva de tom sem raiz quadrada: y = c (a c + b) / (c (d c + e) + 1), ajustada a mesma curva da UE do tonemap_fit.py
(c = luminancia exposta, 0..5,2; erro medido em niveis de 8 bits)."""
import numpy as np
from tonemap_fit import film, srgb
old = lambda c: np.clip((lambda s: s * (4.59453 * s - .200717) / (s * (4.635665 * s - .574979) + 1))(np.sqrt(c)), 0, 1)
def fit(x, y, cw):
    w = cw.copy(); best = None
    for _ in range(400):
        A = np.stack([x * x, x, -y * x * x, -y * x], 1)
        p = np.linalg.lstsq(A * w[:, None], y * w, rcond=None)[0]
        f = (p[0] * x * x + p[1] * x) / (p[2] * x * x + p[3] * x + 1)
        e = np.abs(f - y)
        if best is None or e.max() < best[0]: best = (e.max(), p, e.mean())
        cw = cw * (1 + .6 * e / e.max()); cw /= cw.mean()     # aproxima o minimax
        w = cw / np.abs(p[2] * x * x + p[3] * x + 1)
    return best
if __name__ == '__main__':
    x = np.unique(np.concatenate([np.geomspace(1e-4, 5.2, 700), np.linspace(0.001, 1, 300)])); y = srgb(film(x))
    b = fit(x, y, np.ones_like(x)); p = b[1]
    print('a b d e:', p, 'erro max', b[0], 'medio', b[2], '| curva atual: max', np.abs(old(x) - y).max(), 'medio', np.abs(old(x) - y).mean())
    for v in (.0005, .001, .003, .01, .03, .1, .3, 1, 3, 5.2):
        print(v, 'UE %.4f atual %.4f nova %.4f' % (srgb(film(np.array([v])))[0], old(np.array([v]))[0], v * (p[0] * v + p[1]) / (v * (p[2] * v + p[3]) + 1)))
