# 표면 텍스처 PNG 만들기 (assets/textures/normal_*.png, albedo_*.png)
#
# 프로젝트에 텍스처 이미지가 없어서 높이(height) 함수로 직접 만든다. 표준 라이브러리만 쓴다.
# 사용: python tools/make_textures.py
#
# M10에서 노멀맵만 만들던 make_normal_maps.py를 M14에서 넓혔다.
#   - 노멀맵의 알파 채널에 높이(0 = 낮음, 255 = 높음)를 넣는다 (시차 매핑이 읽는다)
#   - 같은 높이 함수로 무늬가 맞는 알베도(색) 텍스처도 만든다
#
# 노멀맵 규칙
#   - 탄젠트 공간 노멀: x = u가 커지는 쪽(오른쪽), y = v가 커지는 쪽(이미지 아래쪽), z = 표면 바깥
#     (DirectX 방식. 엔진에서 bitangent = cross(normal, tangent)가 v가 커지는 쪽이라 이렇게 맞췄다)
#   - 색 = 노멀 * 0.5 + 0.5
#   - 이미지의 왼쪽 끝과 오른쪽 끝, 위와 아래가 이어지게 만든다 (평면에서 반복해서 붙이기 때문)

import math
import os
import struct
import zlib

SIZE = 256
OUTPUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "textures")


def smoothstep(edge0, edge1, x):
    t = (x - edge0) / (edge1 - edge0)
    if t < 0.0:
        t = 0.0
    if t > 1.0:
        t = 1.0
    return t * t * (3.0 - 2.0 * t)


# ---- 높이 함수: (u, v)는 0 ~ 1, 결과는 0(낮음) ~ 1(높음) ----

def height_tiles(u, v):
    # 2 x 2 타일. 테두리(줄눈)에서 낮아진다
    tiles = 2.0
    fu = (u * tiles) % 1.0
    fv = (v * tiles) % 1.0
    edge = min(fu, 1.0 - fu, fv, 1.0 - fv)
    return smoothstep(0.02, 0.08, edge)


def height_bricks(u, v):
    # 4줄, 한 줄에 벽돌 2개. 홀수 줄은 반 칸 밀어서 엇갈리게 한다
    rows = 4.0
    bricks_per_row = 2.0
    row = math.floor(v * rows)
    fv = (v * rows) % 1.0
    shifted_u = u + (0.5 / bricks_per_row if int(row) % 2 == 1 else 0.0)
    fu = (shifted_u * bricks_per_row) % 1.0
    # 벽돌은 가로로 길어서 세로 줄눈 폭을 가로 기준으로 맞춘다
    edge_u = min(fu, 1.0 - fu) * (rows / bricks_per_row)
    edge_v = min(fv, 1.0 - fv)
    edge = min(edge_u, edge_v)
    return smoothstep(0.03, 0.12, edge)


def height_bumps(u, v):
    # 4 x 4 둥근 돌기 (반구 모양)
    count = 4.0
    fu = (u * count) % 1.0 - 0.5
    fv = (v * count) % 1.0 - 0.5
    radius = 0.38
    d2 = fu * fu + fv * fv
    if d2 >= radius * radius:
        return 0.0
    return math.sqrt(radius * radius - d2) / radius


# ---- 알베도(색) 함수: (u, v, 높이) → (r, g, b) 0 ~ 1 (sRGB, 보이는 색 그대로) ----

def hash_noise(ix, iy, seed):
    # 정수 좌표 → 0 ~ 1 무작위 값. 같은 입력이면 항상 같은 값 (매번 같은 그림이 나오게)
    n = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = n ^ (n >> 16)
    return (n & 0xFFFF) / 65535.0


def grain(u, v, seed):
    # 픽셀 단위 잔 얼룩 (-0.5 ~ 0.5)
    return hash_noise(int(u * SIZE), int(v * SIZE), seed) - 0.5


def albedo_tiles(u, v, height):
    # 크림색 세라믹 타일 + 회색 줄눈. 타일마다 밝기가 조금씩 다르다
    tiles = 2.0
    tile_x = int(math.floor(u * tiles))
    tile_y = int(math.floor(v * tiles))
    shade = 0.92 + 0.08 * hash_noise(tile_x, tile_y, 11) + 0.03 * grain(u, v, 12)
    tile = (0.86 * shade, 0.80 * shade, 0.68 * shade)
    grout = (0.42, 0.40, 0.37)
    return mix_color(grout, tile, height)


def albedo_bricks(u, v, height):
    # 붉은 벽돌 + 밝은 회색 모르타르. 벽돌마다 색이 조금씩 다르다
    rows = 4.0
    bricks_per_row = 2.0
    row = int(math.floor(v * rows))
    shifted_u = u + (0.5 / bricks_per_row if row % 2 == 1 else 0.0)
    brick = int(math.floor(shifted_u * bricks_per_row)) % int(bricks_per_row)
    variation = hash_noise(brick, row, 21)
    speck = grain(u, v, 22)
    r = 0.62 + 0.12 * variation + 0.08 * speck
    g = 0.27 + 0.06 * variation + 0.05 * speck
    b = 0.20 + 0.04 * variation + 0.04 * speck
    mortar = (0.72 + 0.05 * speck, 0.70 + 0.05 * speck, 0.66 + 0.05 * speck)
    return mix_color(mortar, (r, g, b), height)


def albedo_bumps(u, v, height):
    # 짙은 회색 바닥 위에 청록색 둥근 돌기. 돌기 꼭대기로 갈수록 조금 밝다
    base = (0.30 + 0.04 * grain(u, v, 31), 0.31 + 0.04 * grain(u, v, 31), 0.33 + 0.04 * grain(u, v, 31))
    bump = (0.10 + 0.25 * height, 0.48 + 0.20 * height, 0.52 + 0.18 * height)
    amount = smoothstep(0.0, 0.15, height)
    return mix_color(base, bump, amount)


def mix_color(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def make_albedo_pixels(height_function, albedo_function):
    pixels = bytearray()
    for y in range(SIZE):
        for x in range(SIZE):
            u = (x + 0.5) / SIZE
            v = (y + 0.5) / SIZE
            color = albedo_function(u, v, height_function(u, v))
            for c in color:
                value = int(round(c * 255.0))
                if value < 0:
                    value = 0
                if value > 255:
                    value = 255
                pixels.append(value)
    return pixels


# ---- 높이 → 노멀 (알파 = 높이) ----

def make_normal_pixels(height_function, strength):
    # 1. 높이를 먼저 다 구해 둔다 (픽셀 중심)
    heights = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            row.append(height_function((x + 0.5) / SIZE, (y + 0.5) / SIZE))
        heights.append(row)

    # 2. 옆 픽셀과의 차이(기울기)로 노멀을 만든다. 끝에서는 반대쪽 끝을 읽는다 (이어 붙이기)
    pixels = bytearray()
    for y in range(SIZE):
        for x in range(SIZE):
            left = heights[y][(x - 1) % SIZE]
            right = heights[y][(x + 1) % SIZE]
            up = heights[(y - 1) % SIZE][x]
            down = heights[(y + 1) % SIZE][x]
            dh_du = (right - left) * 0.5
            dh_dv = (down - up) * 0.5

            # 높이가 오른쪽으로 올라가면 노멀은 왼쪽(-u)으로 기운다. v도 같다
            nx = -dh_du * strength
            ny = -dh_dv * strength
            nz = 1.0
            length = math.sqrt(nx * nx + ny * ny + nz * nz)
            nx = nx / length
            ny = ny / length
            nz = nz / length

            pixels.append(int(round((nx * 0.5 + 0.5) * 255.0)))
            pixels.append(int(round((ny * 0.5 + 0.5) * 255.0)))
            pixels.append(int(round((nz * 0.5 + 0.5) * 255.0)))
            # 알파: 높이. 시차 매핑에서 "얼마나 파였는지"를 읽는다
            pixels.append(int(round(heights[y][x] * 255.0)))
    return pixels


# ---- PNG 저장 (RGB 또는 RGBA 8비트) ----

def png_chunk(chunk_type, data):
    chunk = struct.pack(">I", len(data)) + chunk_type + data
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return chunk + struct.pack(">I", crc)


def save_png(path, width, height, pixels, channels):
    # 줄마다 앞에 필터 번호 0(없음)을 붙인다
    raw = bytearray()
    stride = width * channels
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * stride:(y + 1) * stride])

    color_type = 2  # RGB
    if channels == 4:
        color_type = 6  # RGBA
    header = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n")
        file.write(png_chunk(b"IHDR", header))
        file.write(png_chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        file.write(png_chunk(b"IEND", b""))


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    # (이름, 높이 함수, 노멀 세기, 알베도 함수). 세기가 클수록 울퉁불퉁하게 보인다
    maps = [
        ("tiles", height_tiles, 12.0, albedo_tiles),
        ("bricks", height_bricks, 10.0, albedo_bricks),
        ("bumps", height_bumps, 6.0, albedo_bumps),
    ]
    for name, height_function, strength, albedo_function in maps:
        normal_path = os.path.join(OUTPUT_DIR, "normal_" + name + ".png")
        save_png(normal_path, SIZE, SIZE, make_normal_pixels(height_function, strength), 4)
        print("저장:", os.path.normpath(normal_path))

        albedo_path = os.path.join(OUTPUT_DIR, "albedo_" + name + ".png")
        save_png(albedo_path, SIZE, SIZE, make_albedo_pixels(height_function, albedo_function), 3)
        print("저장:", os.path.normpath(albedo_path))


if __name__ == "__main__":
    main()
