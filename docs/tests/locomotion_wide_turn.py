# Траектория «звезда -> круг»: бег 3 м/с, азимут 140° -> бег 3 м/с, азимут 27°.
# Разворот 113° шире 90° - остановка, разворот на месте, разгон (правила v0.1).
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

def simulate(schedule, T, v0, az0, dt=0.01):
    v = v0
    az = az0
    wide = False
    ts, azs, vs = [0.0], [az0], [v0]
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

def dir_at(deg, gait):
    return lambda t: ((np.cos(deg * D), np.sin(deg * D)), gait)
def mix(a, b, tc):
    return lambda t: a(t) if t < tc else b(t)

# Старт: бег 3 м/с по азимуту 140°. С t = 1.0 с - цель: бег 3 м/с по азимуту 27°.
ts, azs, vs = simulate(mix(dir_at(140.0, RUN), dir_at(27.0, RUN), 1.0), 3.0, 3.0, 140.0 * D)
print('кадр 0 : az=%6.1f° v=%.2f' % (np.degrees(azs[0]), vs[0]))
print('кадр 100: az=%6.1f° v=%.2f' % (np.degrees(azs[100]), vs[100]))
print('кадр %d: az=%6.1f° v=%.2f' % (len(ts) - 1, np.degrees(azs[-1]), vs[-1]))
zero_at = np.argmax(vs == 0.0) if np.any(vs == 0.0) else -1
print('ноль скорости на кадре', zero_at, 't=%.2f с' % (ts[zero_at] if zero_at >= 0 else -1))

fig = plt.figure(figsize=(14, 7))
axp = fig.add_subplot(1, 2, 1)
axr = fig.add_subplot(1, 2, 2)

# Левая панель: траектория в полярных координатах (X - вверх, направление камеры; Z - вправо).
theta = np.linspace(0, TWO_PI, 200)
for r, color, name in ((WALK, 'tab:green', 'шаг'), (RUN, 'tab:orange', 'бег'), (SPRINT, 'tab:red', 'спринт')):
    axp.plot(r * np.sin(theta), r * np.cos(theta), color=color, ls='--', lw=1, alpha=0.7)
    axp.text(r * np.sin(250 * D) + 0.15, r * np.cos(250 * D), name, fontsize=9, color=color)
sx = vs * np.sin(azs)
sy = vs * np.cos(azs)
# Ноль скорости - в центре: разворот happened там.
axp.plot(sx, sy, color='tab:blue', ls='--', lw=2, label='траектория (звезда → круг)')
axp.plot(sx[0], sy[0], 'g*', ms=14, label='старт: звезда, 3 м/с, 140°')
axp.plot(sx[-1], sy[-1], 'o', color='tab:red', ms=10, label='цель: круг, 3 м/с, 27°')
axp.plot(sx[134], sy[134], 'ks', ms=8, label='остановка t=1.34 с')
axp.plot(0, 0, 'k^', ms=7)
axp.annotate('X', (0, 7.1), fontsize=13, fontweight='bold')
axp.annotate('Z', (7.1, 0), fontsize=13, fontweight='bold')
axp.set_aspect('equal'); axp.set_xlim(-7, 7); axp.set_ylim(-7, 7)
axp.set_title('Траектория: бег 140° → бег 27° (разворот 113° - широкий)', fontsize=11)
axp.grid(alpha=0.3); axp.legend(fontsize=8, loc='upper left')

# Правая панель: скорость и азимут по времени, шаг 0.01 с.
t = ts
axr.plot(t, vs, color='tab:blue', lw=2, label='скорость, м/с (радиус)')
axr.plot(t, np.degrees(np.unwrap(azs)), color='tab:red', lw=2, label='азимут, ° (угол)')
axr.axvline(1.0, color='gray', ls=':', lw=1)
axr.text(1.02, 0.15, 'смена курса\nв 1.0 с', fontsize=8, color='gray')
axr.axvline(1.34, color='gray', ls=':', lw=1)
axr.text(1.36, 0.15, 'ноль, разворот\nна месте', fontsize=8, color='gray')
axr.set_xlabel('время, с'); axr.set_ylabel('значение')
axr.set_title('Скорость и азимут по времени, шаг 0.01 с', fontsize=11)
axr.grid(alpha=0.3); axr.legend(fontsize=8, loc='upper left')

fig.suptitle('Locomotion: широкий поворот - остановка, разворот на месте, разгон', fontsize=13)
fig.tight_layout(rect=(0, 0, 1, 0.955))
fig.savefig('locomotion_wide_turn.png', dpi=140)
fig.savefig('locomotion_wide_turn.svg')
print('done')
