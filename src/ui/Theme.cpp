#include "ui/Theme.h"

namespace dsg::ui
{

namespace
{
Theme& current()
{
    static Theme theme = Theme::dark();
    return theme;
}
} // namespace

const Theme& currentTheme()
{
    return current();
}

void setCurrentTheme(const Theme& theme)
{
    current() = theme;
}

} // namespace dsg::ui
