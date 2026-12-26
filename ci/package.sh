#!/usr/bin/env bash
# package.sh —— 生成可提交的发布包（A 的"发布打包"职责）
# 用法：./ci/package.sh            版本号取自 git describe
#       ./ci/package.sh 1.0.0      手工指定版本号
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

VERSION="${1:-$(git describe --tags --always 2>/dev/null || echo 0.9.0)}"
DIST="$ROOT/dist"
PKG="$DIST/iEye-radar-$VERSION"

echo "==> 版本号: $VERSION"
rm -rf "$PKG" && mkdir -p "$PKG"/{bin,include,docs}

echo "==> Release 编译"
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build build-release -j"$(nproc)" > /dev/null

echo "==> 单测必须全绿才允许打包"
./build-release/test_protocol > /dev/null
./build-release/test_retry > /dev/null

echo "==> 收集产物"
cp build-release/pack_demo build-release/test_protocol build-release/test_retry "$PKG/bin/"
cp common/include/*.h "$PKG/include/"
cp docs/*.md "$PKG/docs/"
cp README.md "$PKG/" 2>/dev/null || true

cat > "$PKG/发布说明.md" <<EOF
# iEye 雷达系统 发布说明 V$VERSION

- 构建时间：$(date '+%Y-%m-%d %H:%M:%S')
- 提交：$(git rev-parse --short HEAD 2>/dev/null || echo "未纳入 Git")
- 协议版本：V1.00.07（brief） / 本组协议库 V$VERSION

## 本版内容

- [ ] 帧头与报文体结构（protocol.h）
- [ ] 编解码与校验（PacketCodec）
- [ ] 命令超时重发状态机（CommandChannel）
- [ ] 集成联调（B 仿真 / C 显示 / D 配置）

## 已知问题

| 编号 | 描述 | 影响 | 计划 |
|---|---|---|---|
| | | | |

## 验证方式

\`\`\`bash
./bin/test_protocol     # 编解码单测
./bin/test_retry        # 时序单测
./bin/pack_demo         # 打印一条 0x3001
\`\`\`
EOF

tar -czf "$DIST/iEye-radar-$VERSION.tar.gz" -C "$DIST" "iEye-radar-$VERSION"
echo "==> 完成：$DIST/iEye-radar-$VERSION.tar.gz"
