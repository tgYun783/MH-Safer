# 2048 변조 시연 전용 이미지 (S7-01). 개발 이미지(docker/Dockerfile)에 scanmem·tmux만 더한다.
# Ubuntu 기본 미러가 막힌 환경이 있어(12-02 확인) 실패하면 KAIST 미러로 다시 받는다.
FROM mh-safer-dev

RUN (apt-get update && apt-get install -y --no-install-recommends scanmem tmux procps) \
 || (sed -i 's#http://\(archive\|security\|ports\).ubuntu.com#http://ftp.kaist.ac.kr#g' \
        /etc/apt/sources.list.d/ubuntu.sources \
     && apt-get update && apt-get install -y --no-install-recommends scanmem tmux procps) \
 && rm -rf /var/lib/apt/lists/*

ENV LANG=C.UTF-8 LC_ALL=C.UTF-8
