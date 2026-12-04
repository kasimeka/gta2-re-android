// Lambdas joined into one visitor, so a std::visit lists every alternative and a new one fails the build.
#pragma once

template <class... Fs>
struct Overloaded : Fs...
{
    using Fs::operator()...;
};
