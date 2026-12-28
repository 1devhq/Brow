#include "brow/ipc.hpp"
#include <stdexcept>

int main() {
    try {
        brow::LocalServer server("brow-test");
    } catch (const std::runtime_error&) {
        return 0;
    }
    return 1;
}
