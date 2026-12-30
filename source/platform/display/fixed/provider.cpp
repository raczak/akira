#include "platform/display/fixed/provider.hpp"

#include <switch.h>

namespace akira::platform::fixed
{

bool FixedDisplayProvider::docked() const
{
    return appletGetOperationMode() == AppletOperationMode_Console;
}

}
