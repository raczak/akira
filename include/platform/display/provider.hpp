#pragma once

namespace akira::platform
{

class DisplayProvider
{
public:
    virtual ~DisplayProvider() = default;

    virtual void prepare() = 0;
    virtual void streaming(bool active) = 0;
    /// Whether the picture goes to a TV right now. Asked while a game plays, when nothing else follows the dock.
    virtual bool docked() const = 0;
};

}
