# Траектория (звезда -> круг) и диаграммы скорости и азимута по времени, шаг 0.01 с.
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

def simulate(schedule, T, dt=0.01):
    # Зеркало Locomotion::step, шаг 0.01 с (каждый кадр - один подшаг 1/60 с).
    v = az = 0.0
    wide = False
    ts, azs, vs = [0.0], [0.0], [0.0]
    t = 0.0
    for _ in range(int(round(T / dt))):
        direction, gait = schedule(t)
        moving = np.hypot(*direction) > 0.0
        course = np.arctan2(direction[1], direction[0]) if moving else az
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
        v = min(target, v + rate * dt) if target > v else max(target, v - rate * dt)
        if moving and not snap and not wide:
            omega = min(TURN, TURN_A / max(v, 1e-9))
            az += np.clip(delta, -omega * dt, omega * dt)
        az = np.remainder(az, TWO_PI)
        t += dt
        ts.append(t); azs.append(az); vs.append(v)
    return np.array(ts), np.array(azs), np.array(vs)

def scenario():
    # Разгон бегом к +X, затем спринт по курсу к +Z (поворот 90°, дуга без смены скорости).
    return lambda t: ((1.0, 0.0), RUN) if t < 1.0 else ((0.0, 1.0), SPRINT)

fig = plt.figure(figsize=(14, 7))
axp = fig.add_subplot(1, 2, 1)
axr = fig.add_subplot(1, 2, 2)

# Левая панель: траектория в полярных координатах - синим пунктиром от звезды (старт) к кругу (цель).
ts, azs, vs = simulate(scenario(), 3.0)
theta = np.linspace(0, TWO_PI, 200)
for r, color, name in ((WALK, 'tab:green', 'шаг'), (RUN, 'tab:orange', 'бег'), (SPRINT, 'tab:red', 'спринт')):
    axp.plot(r * np.sin(theta), r * np.cos(theta), color=color, ls='--', lw=1, alpha=0.7)
    axp.text(r * np.sin(250 * D) + 0.15, r * np.cos(250 * D), name, fontsize=9, color=color)
# Траектория конца вектора скорости: от звезды к кругу, синим пунктиром.
sx = vs * np.sin(azs)
sy = vs * np.cos(azs)
axp.plot(sx, sy, color='tab:blue', ls='--', lw=2, label='траектория (звезда → круг)')
axp.plot(sx[0], sy[0], 'g*', ms=12, label='старт (звезда)')
axp.plot(sx[-1], sy[-1], 'o', color='tab:red', ms=9, label='цель (круг)')
axp.plot(0, 0, 'k^', ms=7)
axp.annotate('X', (0, 7.1), fontsize=13, fontweight='bold')
axp.annotate('Z', (7.1, 0), fontsize=13, fontweight='bold')
axp.set_aspect('equal'); axp.set_xlim(-7, 7); axp.set_ylim(-7, 7)
axp.set_title('Траектория вектора скорости (радиус - скорость, угол - азимут)', fontsize=11)
axp.grid(alpha=0.3); axp.legend(fontsize=8, loc='upper left')

# Правая панель: скорость и азимут по времени, шаг 0.01 с (две кривые в одных осях).
t = ts
axr.plot(t, vs, color='tab:blue', lw=2, label='скорость, м/с (радиус)')
axr.plot(t, np.degrees(np.unwrap(azs)), color='tab:red', lw=2, label='азимут, ° (угол)')
axr.set_xlabel('время, с'); axr.set_ylabel('значение')
axr.set_title('Скорость и азимут по времени, шаг 0.01 с', fontsize=11)
axr.grid(alpha=0.3); axr.legend(fontsize=8, loc='upper left')

fig.suptitle('Locomotion: траектория скорости и азимута; диаграммы по времени с шагом 0.01 с', fontsize=13)
fig.tight_layout(rect=(0, 0, 1, 0.955))
fig.savefig('locomotion_time_diagrams.png', dpi=140)
fig.savefig('locomotion_time_diagrams.svg')
print('frames', len(ts), 'dt', ts[1] - ts[0])
print('done')
