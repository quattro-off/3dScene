# Траектории вектора скорости в осях камеры: X - направление камеры (вверх), Z - вправо.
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

def simulate(schedule, T, dt=1.0 / 240.0):
    # Зеркало Locomotion::step; на каждом кадре (1/60 с) пишется состояние (азимут, скорость).
    v = az = 0.0
    wide = False
    ts, azs, vs = [0.0], [0.0], [0.0]
    t = 0.0
    frames = int(round(T / dt))
    for i in range(frames):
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

def screen(az, v):
    # Экранные координаты: вправо - Z (азимут от X), вверх - X (направление камеры).
    return v * np.sin(az), v * np.cos(az)

def draw(ax, ts, azs, vs, cur_at, title):
    theta = np.linspace(0, TWO_PI, 200)
    for r, color, name in ((WALK, 'tab:green', 'шаг'), (RUN, 'tab:orange', 'бег'), (SPRINT, 'tab:red', 'спринт')):
        ax.plot(r * np.sin(theta), r * np.cos(theta), color=color, ls='--', lw=1, alpha=0.7)
        ax.text(r * np.sin(250 * D) + 0.15, r * np.cos(250 * D), name, fontsize=9, color=color)
    # sx, sy - конец вектора скорости: цвет участка - фаза (разгон зелёный, торможение
    # красный, поворот синий, стояние серый).
    sx, sy = screen(azs, vs)
    for k, color, label in ((cur_at, 'tab:green', 'V current'), (len(ts) - 1, 'tab:red', 'V target')):
        x, y = screen(azs[k], vs[k])
        ax.annotate('', xy=(x, y), xytext=(0, 0), arrowprops=dict(arrowstyle='-|>', color=color, lw=2.5, alpha=0.8))
        ax.text(x + 0.3, y, label, fontsize=10, color=color)
    for i in range(1, len(ts)):                          # траектория поверх стрелок: белый обвод
        ax.plot(sx[i - 1:i + 1], sy[i - 1:i + 1], color='white', lw=5, solid_capstyle='round')
    for i in range(1, len(ts)):
        dv = vs[i] - vs[i - 1]
        da = abs(np.remainder(azs[i] - azs[i - 1], TWO_PI))
        color = 'tab:red' if dv < -1e-9 else ('tab:green' if dv > 1e-9 else ('tab:blue' if da > 1e-9 else 'gray'))
        ax.plot(sx[i - 1:i + 1], sy[i - 1:i + 1], color=color, lw=2.5)
    for k in range(24, len(ts), 24):                     # метки каждые 0.1 с
        ax.plot(sx[k], sy[k], 'o', color='black', ms=3)
    ax.plot(0, 0, 'k^', ms=7)
    ax.annotate('X', (0, 7.1), fontsize=13, fontweight='bold')
    ax.annotate('Z', (7.1, 0), fontsize=13, fontweight='bold')
    ax.set_aspect('equal'); ax.set_xlim(-7.5, 7.5); ax.set_ylim(-7.5, 7.5)
    ax.set_title(title, fontsize=10)
    ax.grid(alpha=0.3)

def dir_at(deg, gait):
    return lambda t: ((np.cos(deg * D), np.sin(deg * D)), gait)

def mix(first, second, t_change):
    return lambda t: first(t) if t < t_change else second(t)

along_x = lambda t: ((1.0, 0.0), WALK)
along_x_sprint = lambda t: ((1.0, 0.0), SPRINT)
rest = lambda t: ((0.0, 0.0), SPRINT)

fig, axs = plt.subplots(2, 2, figsize=(11.5, 10.5))
draw(axs[0][0], *simulate(lambda t: ((1.0, 0.0), WALK) if t < 2.0 else ((1.0, 0.0), SPRINT), 3.0), 480
   , 'Разгон вдоль X: шаг 2 с, затем спринт')
draw(axs[0][1], *simulate(mix(along_x_sprint, rest, 1.0), 2.5), 240
   , 'Торможение со спринта до нуля вдоль X')
draw(axs[1][0], *simulate(mix(dir_at(-50.0, RUN), dir_at(10.0, RUN), 1.0), 2.0), 240
   , 'Поворот курса 60° на бегу: дуга, скорость не меняется')
draw(axs[1][1], *simulate(mix(dir_at(180.0, RUN), along_x_sprint, 1.0), 3.0), 240
   , 'Назад -> вперёд (180°): остановка, разворот на месте, разгон')
fig.suptitle('Траектории вектора скорости в осях камеры (X - направление камеры, Z - вправо)', fontsize=12)
fig.tight_layout(rect=(0, 0, 1, 0.96))
fig.savefig('fig6_velocity_trajectories.png', dpi=140)
fig.savefig('fig6_velocity_trajectories.svg')
print('done')
