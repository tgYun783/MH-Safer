#!/usr/bin/env python3
"""시연 영상에 단계별 자막 띠를 붙인다 (S7-01). 녹화 이미지(record.Dockerfile) 안에서 실행.

사용: python3 caption.py <입력.mp4> <captions.json> <출력.mp4>
영상 아래에 띠를 덧붙이고(터미널 화면을 가리지 않게) 구간마다 자막을 ASS(libass)로 그린다.
drawtext는 Noto CJK에서 한글이 잘려 쓰지 않는다(2026-12-14 확인).
"""
import json
import os
import subprocess
import sys
import tempfile

BAND, SIZE, FONT = 130, 46, "Noto Sans CJK KR"

src, spec, out = sys.argv[1:4]
caps = json.load(open(spec, encoding="utf-8"))["captions"]
w, h = map(int, subprocess.run(
    ["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
     "-of", "csv=p=0", src], capture_output=True, text=True, check=True).stdout.strip().split(","))
H = h + BAND


def ts(t: float) -> str:
    t = min(t, 35999)
    return f"{int(t // 3600)}:{int(t % 3600 // 60):02d}:{t % 60:05.2f}"


ass = [
    "[Script Info]", "ScriptType: v4.00+", f"PlayResX: {w}", f"PlayResY: {H}", "",
    "[V4+ Styles]",
    "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, "
    "Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, "
    "Alignment, MarginL, MarginR, MarginV, Encoding",
    f"Style: Cap,{FONT},{SIZE},&H00FFFFFF,&H00FFFFFF,&H00000000,&H00000000,"
    f"1,0,0,0,100,100,0,0,1,0,0,2,40,40,{(BAND - SIZE) // 2},1", "",
    "[Events]", "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text",
]
for a, b, text in caps:
    ass.append(f"Dialogue: 0,{ts(a)},{ts(b)},Cap,,0,0,0,,{text}")

tmp = tempfile.mkdtemp()
path = os.path.join(tmp, "cap.ass")
with open(path, "w", encoding="utf-8") as f:
    f.write("\n".join(ass) + "\n")
vf = f"pad=iw:ih+{BAND}:0:0:color=0x071B2B,subtitles={path}"
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", src, "-vf", vf,
                "-pix_fmt", "yuv420p", "-movflags", "faststart", out], check=True)
print(out)
