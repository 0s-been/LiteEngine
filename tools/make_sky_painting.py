# 스카이박스 큐브맵 PNG 만들기 (assets/textures/sky_*.png)
#
# 인상주의 유화 느낌의 강변 풍경을 만든다. (모네의 「아르장퇴유의 붉은 보트」 분위기를 참고했다.
# 그림을 옮긴 것이 아니라, 따뜻한 하늘 / 강 건너 나무와 집 / 물에 비친 반사 / 붉은 보트를 높이 함수처럼 식으로 그린다)
# 표준 라이브러리만 쓴다. 사용: python tools/make_sky_painting.py (몇 분 걸린다)
#
# 순서
#   1. 360도 파노라마(가로 = 방위각, 세로 = 높이각)에 장면을 식으로 칠한다 (밑그림)
#   2. 밑그림 위에 짧은 붓터치를 수만 개 덧칠한다. 붓터치 색은 밑그림에서 가져오고 조금씩 흔든다
#   3. 파노라마를 큐브맵 6면으로 잘라 저장한다
#      (면마다 따로 칠하면 면 경계에서 붓터치가 끊겨 이음매가 보여서, 파노라마를 먼저 만든다)
#
# 규칙
#   - 방위각 0도 = +Z, 90도 = +X (엔진의 lightYaw와 같은 방향)
#   - 면 순서와 축은 D3D 큐브맵 규칙: +X, -X, +Y, -Y, +Z, -Z (SkyboxPass.cpp의 GetCubemapDirection과 같다)

import math
import os
import random
import struct
import zlib

PANORAMA_WIDTH = 2048
PANORAMA_HEIGHT = 1024
FACE_SIZE = 512
# 붓터치 크기 배율 (픽셀 단위 크기에 곱한다). 파노라마를 키우면 붓터치도 같이 키운다
BRUSH_SCALE = 1.5
OUTPUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "textures")
FACE_NAMES = ["sky_px.png", "sky_nx.png", "sky_py.png", "sky_ny.png", "sky_pz.png", "sky_nz.png"]

# 붓터치가 칠하는 영역 종류 (붓터치 방향과 크기를 정할 때 쓴다)
REGION_SKY = 0
REGION_TREES = 1
REGION_WATER = 2
REGION_BOAT = 3
REGION_MAST = 4


# ---- 작은 도우미 ----

def clamp01(x):
    if x < 0.0:
        return 0.0
    if x > 1.0:
        return 1.0
    return x


def smoothstep(edge0, edge1, x):
    t = clamp01((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def lerp_color(a, b, t):
    return (lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t))


# ---- 값 노이즈 (가로 방향으로 한 바퀴 돌면 이어지게) ----

def hash2(ix, iy):
    # 정수 두 개 → 0 ~ 1 (같은 입력이면 항상 같은 값)
    n = (ix * 374761393 + iy * 668265263) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = n ^ (n >> 16)
    return (n & 0xFFFF) / 65535.0


def value_noise(u, v, period):
    # u: 0 ~ 1 (방위각), period: 가로 격자 칸 수 (정수라야 한 바퀴 돌았을 때 이어진다)
    x = u * period
    y = v
    ix = math.floor(x)
    iy = math.floor(y)
    fx = x - ix
    fy = y - iy
    sx = fx * fx * (3.0 - 2.0 * fx)
    sy = fy * fy * (3.0 - 2.0 * fy)
    x0 = int(ix) % period
    x1 = (int(ix) + 1) % period
    a = hash2(x0, int(iy))
    b = hash2(x1, int(iy))
    c = hash2(x0, int(iy) + 1)
    d = hash2(x1, int(iy) + 1)
    return lerp(lerp(a, b, sx), lerp(c, d, sx), sy)


def fbm(u, v, period, octaves):
    # 크기가 다른 노이즈 몇 겹을 더한다 (구름, 나무 높이처럼 불규칙한 모양)
    total = 0.0
    amplitude = 0.5
    weight = 0.0
    for i in range(octaves):
        total = total + value_noise(u, v, period) * amplitude
        weight = weight + amplitude
        period = period * 2
        v = v * 2.0
        amplitude = amplitude * 0.5
    return total / weight


# ---- 장면 ----

SKY_HORIZON = (0.96, 0.89, 0.74)   # 수평선 근처: 따뜻한 크림색
SKY_MIDDLE = (0.70, 0.78, 0.86)    # 중간: 옅은 하늘색
SKY_TOP = (0.40, 0.56, 0.80)       # 꼭대기: 파랑
CLOUD_LIGHT = (0.99, 0.95, 0.88)   # 구름 밝은 쪽 (복숭아빛 흰색)
CLOUD_SHADE = (0.76, 0.74, 0.86)   # 구름 그늘 (연보라)
TREE_DARK = (0.20, 0.28, 0.16)
TREE_LIGHT = (0.45, 0.52, 0.24)
TREE_AUTUMN = (0.86, 0.60, 0.24)   # 가을 나무 (황토 / 주황)
TREE_RUST = (0.72, 0.36, 0.18)
BANK_COLOR = (0.62, 0.55, 0.36)    # 강 건너 둑
HOUSE_WALL = (0.90, 0.80, 0.60)
HOUSE_ROOF = (0.74, 0.40, 0.26)
WATER_NEAR_HORIZON = (0.55, 0.66, 0.68)
WATER_DEEP = (0.26, 0.42, 0.50)
HULL_RED = (0.84, 0.22, 0.12)
HULL_DARK = (0.52, 0.12, 0.09)
GUNWALE = (0.93, 0.90, 0.80)       # 뱃전 윗줄
MAST_COLOR = (0.30, 0.22, 0.17)

# 보트: (방위각 도, 반폭 도, 물에 닿는 높이각 도(음수 = 수평선 아래 = 가까움), 선체 높이 도, 돛대 끝 높이각 도)
#   가까운 보트일수록 수평선 아래에 크게 보인다
BOATS = [
    (52.0, 13.0, -8.0, 4.5, 40.0),
    (-38.0, 8.0, -5.0, 3.0, 30.0),
    (-150.0, 12.0, -7.0, 4.0, 36.0),
    (160.0, 6.0, -3.5, 2.0, 22.0),
    (-95.0, 4.0, -2.4, 1.4, 15.0),
    (12.0, 3.0, -1.6, 1.0, 10.0),
]

# 강 건너 집: (가운데 방위각 도, 반폭 도, 높이 도)
HOUSES = [
    (-20.0, 3.0, 3.2), (-14.0, 2.0, 2.6), (95.0, 2.5, 3.0), (101.0, 1.5, 2.2),
    (-110.0, 2.8, 2.8), (130.0, 2.0, 2.4),
]


def angle_difference(a, b):
    # 두 방위각(도)의 차이를 -180 ~ 180으로
    d = (a - b + 180.0) % 360.0 - 180.0
    return d


def tree_top(u):
    # 강 건너 나무 꼭대기 높이각(도). 나무가 불규칙하게 솟도록 노이즈를 쓴다
    return 3.0 + 11.0 * fbm(u, 0.37, 10, 4)


def far_shore(azimuth, elevation, u):
    # 수평선 위 0 ~ 나무 꼭대기: 둑, 집, 나무. 해당 없으면 None
    if elevation < 0.0:
        return None
    if elevation < 0.5:
        return BANK_COLOR
    for (center, half_width, height) in HOUSES:
        if abs(angle_difference(azimuth, center)) < half_width and elevation < height:
            if elevation > height * 0.72:
                return HOUSE_ROOF
            return HOUSE_WALL
    if elevation < tree_top(u):
        # 초록 나무와 가을 나무가 섞인다. 나무 덩어리(방위각 노이즈)마다 색이 다르다
        n = fbm(u, elevation * 0.25, 48, 3)
        green = lerp_color(TREE_DARK, TREE_LIGHT, smoothstep(0.35, 0.75, n))
        clump = fbm(u, 3.7, 20, 3)
        autumn = lerp_color(TREE_RUST, TREE_AUTUMN, smoothstep(0.3, 0.7, n))
        color = lerp_color(green, autumn, smoothstep(0.45, 0.62, clump))
        # 꼭대기 쪽은 하늘빛을 받아 조금 밝게
        top_light = smoothstep(0.6, 1.0, elevation / tree_top(u))
        return lerp_color(color, SKY_HORIZON, top_light * 0.25)
    return None


def sky_color(u, elevation):
    t = elevation / 90.0
    if t < 0.25:
        base = lerp_color(SKY_HORIZON, SKY_MIDDLE, smoothstep(0.0, 0.25, t))
    else:
        base = lerp_color(SKY_MIDDLE, SKY_TOP, smoothstep(0.25, 0.8, t))
    # 뭉게구름: 가로로 길쭉하게(세로 주파수를 크게), 중간 높이에 많이
    n = fbm(u, t * 7.0, 6, 5)
    amount = smoothstep(0.50, 0.68, n) * smoothstep(0.04, 0.15, t) * (1.0 - smoothstep(0.55, 0.85, t))
    shade = fbm(u + 0.13, t * 9.0, 10, 3)
    cloud = lerp_color(CLOUD_SHADE, CLOUD_LIGHT, smoothstep(0.35, 0.65, shade))
    return lerp_color(base, cloud, amount * 0.9)


def scene_above_water(azimuth, elevation, u):
    shore = far_shore(azimuth, elevation, u)
    if shore is not None:
        return shore
    return sky_color(u, elevation)


def boat_at(azimuth, elevation):
    # 보트 선체 / 돛대에 해당하면 (색, 영역), 아니면 None
    for (center, half_width, waterline, hull_height, mast_top) in BOATS:
        dx = angle_difference(azimuth, center)
        hull_top = waterline + hull_height
        # 돛대: 선체 가운데에서 위로. 큰 보트는 돛대 두 개
        mast_width = 0.3 + half_width * 0.02
        mast_positions = [-half_width * 0.15]
        if half_width > 7.0:
            mast_positions.append(half_width * 0.45)
        for mast_x in mast_positions:
            if abs(dx - mast_x) < mast_width and hull_top <= elevation < mast_top:
                return (MAST_COLOR, REGION_MAST)
        # 선체: 아래로 갈수록 좁아지고, 뱃머리(+쪽)는 뾰족하다
        if waterline <= elevation < hull_top:
            h = (elevation - waterline) / hull_height       # 0 = 물, 1 = 뱃전
            left = -half_width * lerp(0.80, 1.0, h)
            right = half_width * lerp(0.55, 1.05, h * h)
            if left < dx < right:
                if h > 0.84:
                    return (GUNWALE, REGION_BOAT)
                return (lerp_color(HULL_DARK, HULL_RED, smoothstep(0.0, 0.7, h)), REGION_BOAT)
    return None


def boat_reflection(azimuth, elevation, u):
    # 물에 비친 보트: 물에 닿는 선 아래로 선체 높이의 1.8배까지, 물결 때문에 끊어진 가로 줄무늬로
    for (center, half_width, waterline, hull_height, mast_top) in BOATS:
        depth = waterline - elevation
        if depth < 0.0 or depth > hull_height * 2.5:
            continue
        wobble = math.sin(depth * 2.7 + u * 40.0) * half_width * 0.08
        dx = angle_difference(azimuth, center) + wobble
        width = half_width * lerp(0.95, 0.6, depth / (hull_height * 2.5))
        if abs(dx) < width:
            broken = value_noise(u, depth * 1.2, 256)
            if broken > 0.25:
                fade = 1.0 - depth / (hull_height * 2.5)
                return (lerp_color(HULL_DARK, HULL_RED, 0.7), 0.85 * fade)
        # 돛대 반사: 흔들리는 가는 선
        mast_dx = angle_difference(azimuth, center) + half_width * 0.15 + math.sin(depth * 1.3) * 0.6
        if abs(mast_dx) < 0.45 and depth < (mast_top - waterline) * 0.5:
            return (MAST_COLOR, 0.5)
    return None


def scene_color(azimuth, elevation):
    # 방향 하나의 밑그림 색과 영역
    u = (azimuth / 360.0) % 1.0

    boat = boat_at(azimuth, elevation)
    if boat is not None:
        return boat

    if elevation >= 0.0:
        shore = far_shore(azimuth, elevation, u)
        if shore is not None:
            return (shore, REGION_TREES)
        return (sky_color(u, elevation), REGION_SKY)

    # 물: 기본 물색 + 위 풍경의 반사(물결로 가로가 흔들린다) + 반짝이는 잔물결
    depth = -elevation
    water = lerp_color(WATER_NEAR_HORIZON, WATER_DEEP, smoothstep(0.0, 55.0, depth))
    ripple = math.sin(depth * 3.1 + 7.0 * fbm(u, depth * 0.4, 32, 2)) * 0.6
    reflected_azimuth = azimuth + ripple
    reflected_u = (reflected_azimuth / 360.0) % 1.0
    reflected = scene_above_water(reflected_azimuth, depth, reflected_u)
    # 물결로 반사가 군데군데 끊긴다 (가로로 긴 노이즈)
    broken = smoothstep(0.3, 0.6, value_noise(u, depth * 0.9, 128))
    reflection_strength = (0.45 + 0.4 * broken) * (1.0 - smoothstep(5.0, 70.0, depth))
    color = lerp_color(water, lerp_color(reflected, water, 0.25), reflection_strength)

    boat_reflect = boat_reflection(azimuth, elevation, u)
    if boat_reflect is not None:
        color = lerp_color(color, boat_reflect[0], boat_reflect[1])

    sparkle = value_noise(u, depth * 2.2, 192)
    if sparkle > 0.78 and depth < 50.0:
        color = lerp_color(color, (0.97, 0.93, 0.80), (sparkle - 0.78) * 3.0)
    return (color, REGION_WATER)


# ---- 1. 밑그림 ----

def make_base_panorama():
    colors = []
    regions = []
    for y in range(PANORAMA_HEIGHT):
        elevation = 90.0 - (y + 0.5) / PANORAMA_HEIGHT * 180.0
        for x in range(PANORAMA_WIDTH):
            azimuth = (x + 0.5) / PANORAMA_WIDTH * 360.0 - 180.0
            color, region = scene_color(azimuth, elevation)
            colors.append(color)
            regions.append(region)
    return colors, regions


# ---- 2. 붓터치 ----

def stroke_shape(region, rng):
    # (길이, 두께, 각도 라디안). 하늘은 비스듬하고 넓게, 나무는 세로로 짧게, 물은 가로로 길게
    if region == REGION_SKY:
        return (rng.uniform(8.0, 18.0), rng.uniform(2.5, 4.5), math.radians(rng.uniform(-35.0, 35.0)))
    if region == REGION_TREES:
        return (rng.uniform(4.0, 9.0), rng.uniform(2.0, 3.5), math.radians(rng.uniform(55.0, 125.0)))
    if region == REGION_WATER:
        return (rng.uniform(10.0, 24.0), rng.uniform(2.0, 3.5), math.radians(rng.uniform(-6.0, 6.0)))
    if region == REGION_MAST:
        return (rng.uniform(3.0, 6.0), 1.0, math.radians(90.0))
    return (rng.uniform(3.0, 6.0), rng.uniform(1.0, 2.0), math.radians(rng.uniform(-10.0, 10.0)))


def paint_strokes(colors, regions):
    rng = random.Random(1874)  # 같은 그림이 나오게 씨앗을 고정한다
    canvas = list(colors)
    stroke_count = PANORAMA_WIDTH * PANORAMA_HEIGHT // 12
    for i in range(stroke_count):
        cx = rng.uniform(0.0, PANORAMA_WIDTH)
        cy = rng.uniform(0.0, PANORAMA_HEIGHT)
        center_index = int(cy) * PANORAMA_WIDTH + int(cx)
        region = regions[center_index]
        length, width, angle = stroke_shape(region, rng)
        length = length * BRUSH_SCALE
        width = width * BRUSH_SCALE

        # 붓터치 색: 밑그림 색을 조금 흔든다 (밝기 ±10%, 채널마다 ±5%)
        base = colors[center_index]
        brightness = 1.0 + rng.uniform(-0.10, 0.10)
        color = (clamp01(base[0] * brightness + rng.uniform(-0.05, 0.05)),
                 clamp01(base[1] * brightness + rng.uniform(-0.05, 0.05)),
                 clamp01(base[2] * brightness + rng.uniform(-0.05, 0.05)))

        # 기울어진 타원 안의 픽셀을 칠한다. 가로는 한 바퀴 돌면 이어진다
        cos_a = math.cos(angle)
        sin_a = math.sin(angle)
        half_length = length * 0.5
        half_width = width * 0.5
        reach = int(half_length) + 1
        for oy in range(-reach, reach + 1):
            py = int(cy) + oy
            if py < 0 or py >= PANORAMA_HEIGHT:
                continue
            for ox in range(-reach, reach + 1):
                along = ox * cos_a + oy * sin_a
                across = -ox * sin_a + oy * cos_a
                if (along / half_length) ** 2 + (across / half_width) ** 2 > 1.0:
                    continue
                px = (int(cx) + ox) % PANORAMA_WIDTH
                index = py * PANORAMA_WIDTH + px
                # 다른 영역 위로는 칠하지 않는다 (돛대나 뱃전 같은 가는 선이 뭉개지지 않게)
                if regions[index] != region:
                    continue
                canvas[index] = lerp_color(canvas[index], color, 0.85)
        if i % 50000 == 0:
            print("붓터치 %d / %d" % (i, stroke_count))
    return canvas


# ---- 3. 큐브맵 면으로 자르기 ----

def cubemap_direction(face, u, v):
    # SkyboxPass.cpp의 GetCubemapDirection과 같다. u, v는 -1 ~ 1 (u 오른쪽, v 아래로 커짐)
    if face == 0:
        return (1.0, -v, -u)
    if face == 1:
        return (-1.0, -v, u)
    if face == 2:
        return (u, 1.0, v)
    if face == 3:
        return (u, -1.0, -v)
    if face == 4:
        return (u, -v, 1.0)
    return (-u, -v, -1.0)


def sample_panorama(canvas, azimuth, elevation):
    # 쌍선형 보간. 가로는 감싸고 세로는 끝에서 자른다
    fx = (azimuth + 180.0) / 360.0 * PANORAMA_WIDTH - 0.5
    fy = (90.0 - elevation) / 180.0 * PANORAMA_HEIGHT - 0.5
    if fy < 0.0:
        fy = 0.0
    if fy > PANORAMA_HEIGHT - 1:
        fy = PANORAMA_HEIGHT - 1
    x0 = math.floor(fx)
    y0 = int(math.floor(fy))
    tx = fx - x0
    ty = fy - y0
    y1 = min(y0 + 1, PANORAMA_HEIGHT - 1)
    xa = int(x0) % PANORAMA_WIDTH
    xb = (int(x0) + 1) % PANORAMA_WIDTH
    top = lerp_color(canvas[y0 * PANORAMA_WIDTH + xa], canvas[y0 * PANORAMA_WIDTH + xb], tx)
    bottom = lerp_color(canvas[y1 * PANORAMA_WIDTH + xa], canvas[y1 * PANORAMA_WIDTH + xb], tx)
    return lerp_color(top, bottom, ty)


def make_face(canvas, face):
    pixels = bytearray()
    for y in range(FACE_SIZE):
        for x in range(FACE_SIZE):
            u = (x + 0.5) / FACE_SIZE * 2.0 - 1.0
            v = (y + 0.5) / FACE_SIZE * 2.0 - 1.0
            dx, dy, dz = cubemap_direction(face, u, v)
            length = math.sqrt(dx * dx + dy * dy + dz * dz)
            azimuth = math.degrees(math.atan2(dx, dz))  # 0도 = +Z, 90도 = +X
            elevation = math.degrees(math.asin(dy / length))
            r, g, b = sample_panorama(canvas, azimuth, elevation)
            pixels.append(int(round(clamp01(r) * 255.0)))
            pixels.append(int(round(clamp01(g) * 255.0)))
            pixels.append(int(round(clamp01(b) * 255.0)))
    return pixels


# ---- PNG 저장 (RGB 8비트, make_normal_maps.py와 같다) ----

def png_chunk(chunk_type, data):
    chunk = struct.pack(">I", len(data)) + chunk_type + data
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return chunk + struct.pack(">I", crc)


def save_png(path, width, height, rgb_pixels):
    raw = bytearray()
    stride = width * 3
    for y in range(height):
        raw.append(0)
        raw.extend(rgb_pixels[y * stride:(y + 1) * stride])

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n")
        file.write(png_chunk(b"IHDR", header))
        file.write(png_chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        file.write(png_chunk(b"IEND", b""))


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    print("밑그림...")
    colors, regions = make_base_panorama()
    print("붓터치...")
    canvas = paint_strokes(colors, regions)
    for face in range(6):
        path = os.path.join(OUTPUT_DIR, FACE_NAMES[face])
        save_png(path, FACE_SIZE, FACE_SIZE, make_face(canvas, face))
        print("저장:", os.path.normpath(path))


if __name__ == "__main__":
    main()
