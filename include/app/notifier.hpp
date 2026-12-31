#pragma once

#include <string>

namespace akira::app {

class Notifier {
public:
    virtual ~Notifier() = default;

    virtual void notify(std::string text) = 0;
    /// Takes away what is still shown, for a notifier that keeps it on screen.
    virtual void clear() {}
};

}
