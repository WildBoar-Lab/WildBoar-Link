#include <assert.h>
#include "../flipper/link_tabs.h"

int main(void) {
    const LinkTab order[] = {LinkTabHome, LinkTabWifi, LinkTabBle, LinkTabSaved, LinkTabHardware};
    _Static_assert(sizeof(order) / sizeof(*order) == LinkTabCount, "Missing tab");
    for(unsigned i = 0; i < LinkTabCount; ++i) {
        assert(link_tab_step(order[i], true) == order[(i + 1) % LinkTabCount]);
        assert(link_tab_step(order[i], false) == order[(i + LinkTabCount - 1) % LinkTabCount]);
    }
    assert(link_tab_action(InputKeyLeft) == LinkTabPrevious);
    assert(link_tab_action(InputKeyRight) == LinkTabNext);
    assert(link_tab_action(InputKeyOk) == LinkTabOpen);
    assert(link_tab_action(InputKeyBack) == LinkTabExit);
    assert(link_tab_action(InputKeyUp) == LinkTabIgnore);
    assert(link_tab_action(InputKeyDown) == LinkTabIgnore);
}
