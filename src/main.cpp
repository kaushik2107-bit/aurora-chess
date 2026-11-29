#include "bench.hpp"
#include "engine.hpp"
#include "uci.hpp"

#include <charconv>
#include <iostream>
#include <string_view>

int main(int argc, char* argv[])
{
    // "aurora bench [depth]" is what OpenBench runs to get the node signature and the nps used for scaling.
    if (argc > 1 && std::string_view{argv[1]} == "bench")
    {
        std::size_t depth = aurora::chess::kDefaultBenchDepth;
        if (argc > 2)
        {
            const std::string_view text{argv[2]};
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), depth);
            if (error != std::errc{} || end != text.data() + text.size() || depth == 0)
            {
                std::cerr << "usage: " << argv[0] << " bench [depth]\n";
                return 1;
            }
        }
        (void)aurora::chess::run_bench(std::cout, depth);
        return 0;
    }

    aurora::chess::Engine engine{"Aurora"};
    std::cout << engine.describe() << '\n';
    aurora::chess::run_uci_loop(engine, std::cin, std::cout);
    return 0;
}
