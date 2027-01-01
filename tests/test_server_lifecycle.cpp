#include "../server/lifecycle.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "CHECK " << __LINE__ << ": " << #x << '\n'; std::abort(); } } while (false)
int main() {
    using namespace server_config;
    Settings s{};
    s.on_empty = Action::Stop; s.idle_seconds = 5;
    server_lifecycle::Policy p;
    CHECK(!p.update(s,0,false,0));
    CHECK(!p.update(s,1,false,1));
    CHECK(!p.update(s,0,false,2));
    CHECK(!p.update(s,0,false,6));
    CHECK(!p.update(s,1,false,7));
    CHECK(!p.update(s,0,false,8));
    CHECK(p.update(s,0,false,13));
    s.on_empty = Action::Continue;
    CHECK(!p.update(s,0,false,100));
    s.on_finished = Action::Stop;
    CHECK(p.update(s,1,true,100));
    server_lifecycle::install();
    std::raise(SIGTERM);
    CHECK(server_lifecycle::requested);
}
