#include "config.h"
#include <iostream>
#define CHECK(expr) do { if (!(expr)) { std::cerr << #expr << " failed at " << __LINE__; return 1; } } while (false)

int main() {
    using namespace radar::cfg;
    Store store;
    // 确认当前没有配置。
    CHECK(!store.read());
    CHECK(store.apply("0","360.00") == Result::applied);
    CHECK(store.read()->start_001deg == 0 && store.read()->end_001deg == 36000);
    CHECK(store.apply("359.99","1.2") == Result::applied);
    // 分别检查起点和终点的越界、格式及精度错误。
    for (auto invalid : {"", "-1", "360.01", "361", "1.001", "1.", ".1", "1e2",
                         "NaN", " 3", "4x", "1.2.", "9999999999999999"}) {
        CHECK(store.apply(invalid,"0") == Result::invalidStart);
        CHECK(store.apply("0",invalid) == Result::invalidEnd);
    }
    CHECK(store.apply("4","5",true) == Result::simulatedFailure);
    // 失败后仍应读到之前设置的跨零区间。
    const auto saved = store.read();
    CHECK(saved && saved->start_001deg == 35999 && saved->end_001deg == 120);
    store.reset();
    // 确认当前没有配置。
    CHECK(!store.read());
    CHECK(store.save() == Result::empty);
    for (auto byte : saved->reserved) CHECK(byte == 0);
}
