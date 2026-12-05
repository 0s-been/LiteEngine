# 노멀맵 PNG 만들기 (assets/textures/normal_*.png)
#
# 프로젝트에 텍스처 이미지가 없어서 높이(height) 함수로 직접 만든다. 표준 라이브러리만 쓴다.
# 사용: python tools/make_normal_maps.py
#
# 규칙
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


# ---- 높이 → 노멀 ----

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
    return pixels


# ---- PNG 저장 (RGB 8비트) ----

def png_chunk(chunk_type, data):
    chunk = struct.pack(">I", len(data)) + chunk_type + data
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return chunk + struct.pack(">I", crc)


def save_png(path, width, height, rgb_pixels):
    # 줄마다 앞에 필터 번호 0(없음)을 붙인다
    raw = bytearray()
    stride = width * 3
    for y in range(height):
        raw.append(0)
        raw.extend(rgb_pixels[y * stride:(y + 1) * stride])

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8비트, 컬러 타입 2 = RGB
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n")
        file.write(png_chunk(b"IHDR", header))
        file.write(png_chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        file.write(png_chunk(b"IEND", b""))


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    # (파일 이름, 높이 함수, 세기). 세기가 클수록 울퉁불퉁하게 보인다
    maps = [
        ("normal_tiles.png", height_tiles, 12.0),
        ("normal_bricks.png", height_bricks, 10.0),
        ("normal_bumps.png", height_bumps, 6.0),
    ]
    for name, height_function, strength in maps:
        pixels = make_normal_pixels(height_function, strength)
        path = os.path.join(OUTPUT_DIR, name)
        save_png(path, SIZE, SIZE, pixels)
        print("저장:", os.path.normpath(path))


if __name__ == "__main__":
    main()
