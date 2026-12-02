#include "test-common.h"
#include <sigslot/signal.hpp>
#include <cassert>
#include <memory>
#include <vector>

// Slots that connect or disconnect slots of the signal they are called from,
// for signal and signal_st.

static int free_calls = 0;
static void free_slot() { ++free_calls; }

// a slot disconnects itself, its neighbours keep being called
template <template <typename...> class SIG_T>
void test_self_disconnection() {
    SIG_T<> sig;
    int a = 0, b = 0, c = 0;

    sig.connect([&] { ++a; });
    sig.connect_extended([&] (sigslot::connection &conn) { ++b; conn.disconnect(); });
    sig.connect([&] { ++c; });

    sig();
    assert(a == 1 && b == 1 && c == 1);
    assert(sig.slot_count() == 2);

    sig();
    assert(a == 2 && b == 1 && c == 2);
}

// a slot disconnects another slot of the same group that has not been called yet
template <template <typename...> class SIG_T>
void test_disconnection_of_later_slot() {
    SIG_T<> sig;
    int a = 0, b = 0, c = 0, d = 0;
    sigslot::connection cc;

    sig.connect([&] { ++a; cc.disconnect(); });
    sig.connect([&] { ++b; });
    cc = sig.connect([&] { ++c; });
    sig.connect([&] { ++d; });

    sig();
    assert(a == 1 && b == 1 && c == 0 && d == 1);
    assert(sig.slot_count() == 3);
}

// a slot disconnects another slot of the same group that has already been called
template <template <typename...> class SIG_T>
void test_disconnection_of_earlier_slot() {
    SIG_T<> sig;
    int a = 0, b = 0, c = 0, d = 0;
    sigslot::connection ca;

    ca = sig.connect([&] { ++a; });
    sig.connect([&] { ++b; });
    sig.connect([&] { ++c; ca.disconnect(); });
    sig.connect([&] { ++d; });

    sig();
    assert(a == 1 && b == 1 && c == 1 && d == 1);

    sig();
    assert(a == 1 && b == 2 && c == 2 && d == 2);
}

// a slot disconnects slots of later groups through a scoped connection
template <template <typename...> class SIG_T>
void test_disconnection_in_other_group() {
    SIG_T<> sig;
    std::vector<int> order;
    auto sc = std::make_unique<sigslot::scoped_connection>();

    sig.connect([&] { order.push_back(0); sc.reset(); }, 0);
    *sc = sig.connect([&] { order.push_back(1); }, 1);
    sig.connect([&] { order.push_back(2); }, 2);

    sig();
    sig();
    assert((order == std::vector<int>{0, 2, 0, 2}));
}

// a slot connects a new slot on every emission
template <template <typename...> class SIG_T>
void test_connection_in_slot() {
    SIG_T<> sig;
    int added = 0;

    sig.connect([&] { sig.connect([&] { ++added; }); });

    sig();
    assert(added == 0);
    sig();
    assert(added == 1);
    sig();
    assert(added == 3);
    assert(sig.slot_count() == 4);
}

// a slot connects many slots in its own group and in new groups around it
template <template <typename...> class SIG_T>
void test_many_connections_in_slot() {
    SIG_T<> sig;
    std::vector<int> order;
    int same = 0, x = 0;
    bool done = false;

    sig.connect([&] {
        order.push_back(0);
        if (done) {
            return;
        }
        done = true;
        for (int i = 0; i < 100; ++i) {
            sig.connect([&] { ++same; }, 0);
        }
        for (int g = -50; g < 0; ++g) {
            sig.connect([&order, g] { order.push_back(g); }, g);
        }
        sig.connect([&] { order.push_back(1); }, 1);
    }, 0);
    sig.connect([&] { ++x; }, 0);
    sig.connect([&] { order.push_back(2); }, 2);

    sig();
    assert((order == std::vector<int>{0, 2}));
    assert(same == 0 && x == 1);
    assert(sig.slot_count() == 154);

    order.clear();
    sig();
    assert(same == 100 && x == 2);
    assert(order.size() == 53);
    for (int i = 0; i < 50; ++i) {
        assert(order[std::size_t(i)] == i - 50);
    }
    assert(order[50] == 0 && order[51] == 1 && order[52] == 2);
}

// slots disconnect during a nested emission, outer emission must not call them
template <template <typename...> class SIG_T>
void test_nested_emission_disconnection() {
    SIG_T<> sig;
    int depth = 0;
    int a = 0, b = 0, c = 0, d = 0, e = 0;
    sigslot::connection cc;

    sig.connect([&] {
        ++a;
        if (depth == 0) {
            ++depth;
            sig();
            --depth;
        }
    }, 0);
    sig.connect_extended([&] (sigslot::connection &conn) {
        ++b;
        conn.disconnect();
        cc.disconnect();
        sig.connect([&] { ++e; }, 3);
    }, 1);
    cc = sig.connect([&] { ++c; }, 2);
    sig.connect([&] { ++d; }, 3);

    sig();
    // inner emission: a, b, d; outer emission after its return: d
    assert(a == 2 && b == 1 && c == 0 && d == 2 && e == 0);

    sig();
    assert(a == 4 && b == 1 && c == 0 && d == 4 && e == 2);
}

// a tracked slot whose object has expired removes itself during the emission
template <template <typename...> class SIG_T>
void test_expired_tracked_slot() {
    SIG_T<> sig;
    int a = 0, t = 0, b = 0, c = 0;
    auto obj = std::make_shared<int>(0);

    sig.connect([&] { ++a; });
    sig.connect([&] { ++t; }, obj);
    sig.connect([&] { ++b; });
    sig.connect([&] { ++c; });
    obj.reset();

    sig();
    assert(a == 1 && t == 0 && b == 1 && c == 1);
    assert(sig.slot_count() == 3);
}

// a slot destroys the object tracked by a later slot during the emission
template <template <typename...> class SIG_T>
void test_tracked_object_expires_in_slot() {
    SIG_T<> sig;
    int a = 0, t = 0, u = 0, b = 0;
    auto obj = std::make_shared<int>(0);

    sig.connect([&] { ++a; obj.reset(); }, 0);
    sig.connect([&] { ++t; }, obj, 1);
    sig.connect([&] { ++u; }, 1);
    sig.connect([&] { ++b; }, 2);

    sig();
    assert(a == 1 && t == 0 && u == 1 && b == 1);
    sig();
    assert(a == 2 && t == 0 && u == 2 && b == 2);
    assert(sig.slot_count() == 3);
}

// 1000 slots that each disconnect themselves
template <template <typename...> class SIG_T>
void test_many_self_disconnections() {
    SIG_T<> sig;
    std::vector<int> calls(1000, 0);

    for (std::size_t i = 0; i < calls.size(); ++i) {
        sig.connect_extended([&calls, i] (sigslot::connection &conn) {
            ++calls[i];
            conn.disconnect();
        });
    }

    sig();
    for (auto c : calls) {
        assert(c == 1);
    }
    assert(sig.slot_count() == 0);

    sig();
    for (auto c : calls) {
        assert(c == 1);
    }
}

// slots that disconnect themselves and connect a replacement
template <template <typename...> class SIG_T>
void test_replacement_churn() {
    SIG_T<> sig;
    int calls = 0;

    struct replacer {
        void operator()(sigslot::connection &conn) const {
            ++*calls;
            conn.disconnect();
            sig->connect_extended(replacer{sig, calls});
        }
        SIG_T<> *sig;
        int *calls;
    };

    for (int i = 0; i < 100; ++i) {
        sig.connect_extended(replacer{&sig, &calls});
    }

    for (int e = 1; e <= 10; ++e) {
        sig();
        assert(calls == 100 * e);
        assert(sig.slot_count() == 100);
    }
}

// the callable of a slot stays alive while the slot runs after disconnecting itself
template <template <typename...> class SIG_T>
void test_slot_alive_during_call() {
    SIG_T<> sig;
    auto destroyed = std::make_shared<bool>(false);
    long sum = 0;

    struct canary {
        explicit canary(std::shared_ptr<bool> d) : flag{std::move(d)}, data(1000, 1) {}
        canary(const canary &) = default;
        canary(canary &&) = default;
        ~canary() { if (flag) *flag = true; }
        std::shared_ptr<bool> flag;
        std::vector<int> data;
    };

    canary can{destroyed};
    sig.connect_extended([&sum, can] (sigslot::connection &conn) {
        conn.disconnect();
        assert(!*can.flag);
        for (auto v : can.data) {
            sum += v;
        }
    });
    can.flag.reset();

    sig();
    assert(sum == 1000);
    assert(*destroyed);
}

// a slot disconnects all the slots through the signal
template <template <typename...> class SIG_T>
void test_disconnect_all_in_slot() {
    SIG_T<> sig;
    std::vector<int> data(100, 1);
    int a = 0, b = 0, c = 0;
    long sum = 0;

    sig.connect([&] { ++a; });
    sig.connect([&, data] {
        ++b;
        sig.disconnect_all();
        for (auto v : data) {
            sum += v;
        }
    });
    sig.connect([&] { ++c; });

    sig();
    assert(a <= 1 && b == 1 && c <= 1 && sum == 100);
    assert(sig.slot_count() == 0);

    sig();
    assert(a <= 1 && b == 1 && c <= 1);
}

// a slot disconnects its own group and another group through the signal
template <template <typename...> class SIG_T>
void test_disconnect_group_in_slot() {
    SIG_T<> sig;
    std::vector<int> data(100, 1);
    int a = 0, b = 0, c = 0;
    long sum = 0;

    sig.connect([&, data] {
        ++a;
        sig.disconnect(0);
        sig.disconnect(1);
        for (auto v : data) {
            sum += v;
        }
    }, 0);
    sig.connect([&] { ++b; }, 0);
    sig.connect([&] { ++c; }, 2);

    sig();
    assert(a == 1 && b <= 1 && c == 1 && sum == 100);
    assert(sig.slot_count() == 1);

    sig();
    assert(a == 1 && b <= 1 && c == 2);
}

// a slot disconnects all the slots bound to a callable, itself included
template <template <typename...> class SIG_T>
void test_disconnect_callable_in_slot() {
    SIG_T<> sig;
    int a = 0, b = 0;
    free_calls = 0;

    sig.connect(free_slot);
    sig.connect([&] { ++a; sig.disconnect(free_slot); });
    sig.connect(free_slot);
    sig.connect([&] { ++b; });
    sig.connect(free_slot);

    sig();
    assert(a == 1 && b == 1 && free_calls <= 3);
    assert(sig.slot_count() == 2);

    const int before = free_calls;
    sig();
    assert(a == 2 && b == 2 && free_calls == before);
}

template <template <typename...> class SIG_T>
void test_all() {
    test_self_disconnection<SIG_T>();
    test_disconnection_of_later_slot<SIG_T>();
    test_disconnection_of_earlier_slot<SIG_T>();
    test_disconnection_in_other_group<SIG_T>();
    test_connection_in_slot<SIG_T>();
    test_many_connections_in_slot<SIG_T>();
    test_nested_emission_disconnection<SIG_T>();
    test_expired_tracked_slot<SIG_T>();
    test_tracked_object_expires_in_slot<SIG_T>();
    test_many_self_disconnections<SIG_T>();
    test_replacement_churn<SIG_T>();
    test_slot_alive_during_call<SIG_T>();
    test_disconnect_all_in_slot<SIG_T>();
    test_disconnect_group_in_slot<SIG_T>();
    test_disconnect_callable_in_slot<SIG_T>();
}

int main() {
    test_all<sigslot::signal_st>();
    test_all<sigslot::signal>();
    return 0;
}
