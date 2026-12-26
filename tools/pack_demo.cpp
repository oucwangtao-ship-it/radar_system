// pack_demo.cpp —— 最小演示：造一条 0x3001 帧，打印十六进制，再解析回来
// 用途：S1 里程碑 "一条 0x3001 端到端跑通" 的发送端
// 用法：./pack_demo                      （只打印，CRC-16）
//       ./pack_demo sum                  （改和校验）
//       ./pack_demo crc 127.0.0.1:8888   （打包并通过 UDP 发出去）
#include "packet_codec.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace ieye;

static bool sendUdp(const std::vector<uint8_t>& pkt, const char* ep) {
    char ip[64] = {0};
    int port = 0;
    if (std::sscanf(ep, "%63[^:]:%d", ip, &port) != 2) {
        std::printf("bad endpoint, use ip:port\n");
        return false;
    }
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        std::perror("socket");
        return false;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    ::inet_pton(AF_INET, ip, &addr.sin_addr);
    const ssize_t n = ::sendto(fd, pkt.data(), pkt.size(), 0,
                               reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    ::close(fd);
    if (n != static_cast<ssize_t>(pkt.size())) {
        std::perror("sendto");
        return false;
    }
    std::printf("已通过 UDP 发送 %zd 字节到 %s\n", n, ep);
    return true;
}

int main(int argc, char** argv) {
    TxContext ctx;
    ctx.dev_id = kRadarDevId16; // 见 protocol.h：80001 超 uint16，暂取低 16 位
    const char* endpoint = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "sum") == 0) ctx.checksum_type = kChecksumSum;
        else if (std::strcmp(argv[i], "crc") == 0) ctx.checksum_type = kChecksumCrc16;
        else if (std::strchr(argv[i], ':') != nullptr) endpoint = argv[i];
    }

    TrackReportBody body;
    std::memset(&body, 0, sizeof(body));
    body.ins_valid = 0x01;
    body.lon = 120.3158;  // 雷达位置：青岛附近
    body.lat = 36.0652;
    body.alt = 15.0f;
    body.track.batch_no = 101;
    body.track.lon = 120.3250;
    body.track.lat = 36.0700;
    body.track.alt = 260.0f;
    body.track.distance = 3200.5f;
    body.track.azimuth = 45.0f;
    body.track.elevation = 4.6f;
    body.track.speed = 22.5f;
    body.track.course = 270.0f;
    body.track.intensity = -35.5f;
    body.track.target_type = kTargetRotor;
    body.track.target_size = 0;
    body.track.point_type = 0;
    body.track.track_type = kTrackFollow;
    body.track.quality = 92;

    auto pkt = encodePacket(ctx, kMsgTrack, body);

    std::printf("msg_id=%s  len=%zu  checksum_type=%s\n\n", msgIdToString(kMsgTrack).c_str(),
                pkt.size(), pkt[26] == kChecksumCrc16 ? "CRC-16" : "SUM");
    std::printf("%s\n", hexDump(pkt.data(), pkt.size()).c_str());

    // 反向解析：证明"我发出去的字节，别人按同一份 protocol.h 能读懂"
    FrameHead head;
    TrackReportBody parsed;
    DecodeError err;
    if (!decodePacket(pkt.data(), pkt.size(), head, parsed, err)) {
        std::printf("decode failed: %s\n", err.what.c_str());
        return 1;
    }
    std::printf("解析结果：批号=%u 距离=%.1f m 方位=%.1f deg 速度=%.1f m/s 类型=0x%02X 质量=%u%%\n",
                parsed.track.batch_no, parsed.track.distance, parsed.track.azimuth,
                parsed.track.speed, parsed.track.target_type, parsed.track.quality);
    std::printf("帧头：seq=%u msg_count=%u utc_ms=%llu dev_id=%u\n", head.seq, head.msg_count,
                (unsigned long long)head.utc_ms, head.dev_id);

    if (endpoint && !sendUdp(pkt, endpoint)) return 1;
    return 0;
}
