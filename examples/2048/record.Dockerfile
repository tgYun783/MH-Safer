# 2048 시연 자동 녹화 이미지 (S7-01). 시연 이미지에 영상 변환 도구를 더한다.
# agg: asciinema 녹화(.cast) → GIF, ffmpeg: GIF → MP4, Noto CJK: 한글 글꼴
FROM mh-safer-demo

RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg fonts-noto-cjk fonts-dejavu-core curl \
 && rm -rf /var/lib/apt/lists/* \
 && ARCH=$(uname -m) \
 && curl -fsSL -o /usr/local/bin/agg \
      "https://github.com/asciinema/agg/releases/download/v1.5.0/agg-${ARCH}-unknown-linux-gnu" \
 && chmod +x /usr/local/bin/agg
