# 20 случайных сценариев Locomotion: равномерные начальные и конечные значения.
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import numpy as np

WALK, RUN, SPRINT = 1.4, 3.0, 6.0
ACC, DEC = 4.0, 9.0
TURN = 2.0 * np.pi
TURN_A = 12.0
TWO_PI = 2.0 * np.pi
SNAP, WIDE = 0.5, np.pi / 2
D = np.pi / 180.0
GAITS = (WALK, RUN, SPRINT)
NAMES = ('шаг', 'бег', 'спринт')

def simulate(schedule, T, v0, az0, dt=1.0 / 240.0):
    # Зеркало Locomotion::step с произвольным начальным состоянием (v0, az0).
    v = v0
    az = az0
    wide = False
    ts, azs, vs = [0.0], [az0], [v0]
    t = 0.0
    for _ in range(int(round(T / dt))):
        direction, gait = schedule(t)
        length = np.hypot(*direction)
        moving = length > 0.0
        course = np.arctan2(direction[1], direction[0]) if moving else az
        h = dt / max(1, int(np.ceil(dt / (1.0 / 60.0))))
        for _ in range(int(round(dt / h))):
            delta = np.remainder(course - az, TWO_PI)
            if not moving:
                wide = False
            elif wide:
                if v == 0.0:
                    az = course
                    wide = False
            elif v >= SNAP and abs(delta) > WIDE:
                wide = True
            snap = moving and not wide and v < SNAP
            if snap:
                az = course
            target = 0.0 if (not moving or wide) else gait
            rate = ACC if target > v else DEC
            v = min(target, v + rate * h) if target > v else max(target, v - rate * h)
            if moving and not snap and not wide:
                omega = min(TURN, TURN_A / max(v, 1e-9))
                az += np.clip(delta, -omega * h, omega * h)
        t += dt
        ts.append(t); azs.append(az); vs.append(v)
    return np.array(ts), np.array(azs), np.array(vs)

def draw(ax, ts, azs, vs, title):
    theta = np.linspace(0, TWO_PI, 120)
    for r, color in ((WALK, 'tab:green'), (RUN, 'tab:orange'), (SPRINT, 'tab:red')):
        ax.plot(r * np.sin(theta), r * np.cos(theta), color=color, ls='--', lw=1.0, alpha=0.8)
    sx = vs * np.sin(azs)
    sy = vs * np.cos(azs)
    def phase(i):
        dv = vs[i] - vs[i - 1]
        da = abs(np.remainder(azs[i] - azs[i - 1], TWO_PI))
        return 'tab:red' if dv < -1e-9 else ('tab:green' if dv > 1e-9 else ('tab:blue' if da > 1e-9 else 'gray'))
    i = 1
    while i < len(ts):                                   # соседние сегменты одной фазы - одна линия
        color = phase(i)
        j = i
        while j + 1 < len(ts) and phase(j + 1) == color:
            j += 1
        ax.plot(sx[i - 1:j + 1], sy[i - 1:j + 1], color=color, lw=1.6)
        i = j + 1
    for k in range(48, len(ts), 48):                     # метки каждые 0.2 с
        ax.plot(sx[k], sy[k], 'o', color='black', ms=2)
    ax.plot(sx[0], sy[0], 'ks', ms=4)                    # начало и конец
    ax.plot(sx[-1], sy[-1], 'k*', ms=8)
    ax.set_aspect('equal'); ax.set_xlim(-7, 7); ax.set_ylim(-7, 7)
    ax.tick_params(labelsize=6)
    ax.set_title(title, fontsize=8)
    ax.grid(alpha=0.25)

def main():
    rng = np.random.default_rng(20261227)
    fig, axs = plt.subplots(4, 5, figsize=(22, 17.5))
    for i, ax in enumerate(axs.ravel()):
        phi0 = rng.uniform(0, 360)
        v0 = rng.uniform(0, SPRINT)
        g0 = int(rng.integers(0, 3))
        phi1 = rng.uniform(0, 360)
        g1 = int(rng.integers(0, 3))
        d0 = (np.cos(phi0 * D), np.sin(phi0 * D))
        d1 = (np.cos(phi1 * D), np.sin(phi1 * D))
        ts, azs, vs = simulate(lambda t: (d0, GAITS[g0]) if t < 1.0 else (d1, GAITS[g1])
                             , 3.0, v0, phi0 * D)
        draw(ax, ts, azs, vs
           , '#%d: старт φ=%3.0f° v=%.1f %s → φ=%3.0f° %s' % (i + 1, phi0, v0, NAMES[g0], phi1, NAMES[g1]))
    fig.suptitle('20 случайных сценариев Locomotion: равномерные начальные и конечные значения '
                 '(seed 20261227; квадрат - старт, звезда - конец, точки - 0.2 с)', fontsize=13)
    fig.tight_layout(rect=(0, 0, 1, 0.965))
    fig.savefig('locomotion_random_scenarios.png', dpi=100)
    fig.savefig('locomotion_random_scenarios.svg')
    print('done')

main()
