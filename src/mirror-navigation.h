#pragma once

namespace mirror {
enum class MirrorMove { None, Enter, Return };
constexpr U LIST_ROUTE=0x8407A6EC;

// 仅观察当前绑定。目录地址只在同一轮中比较，不把预取事件当作确认。
struct MirrorNavigation {
    U session{},entered{},returned{};
    Cell model{},page{},manager{},root{},store{},confirm{},back{};
    Cell candidate{},since{};
    U candidateKey{};
    bool inside{},byKey{},focused{};

    void input(Cell tick,bool accept,bool cancel) {
        if (accept || cancel) {
            confirm=accept && focused && !inside ? tick : 0;
            back=cancel ? tick : 0;
        }
    }

    static bool recent(Cell now,Cell tick) {
        return tick && now>=tick && now-tick<=850;
    }

    MirrorMove observe(U epoch,Cell now,const SelectionSnapshot& s) {
        if (session!=epoch || model!=s.model || page!=s.page || manager!=s.manager) {
            session=epoch;
            model=s.model;
            page=s.page;
            manager=s.manager;
            root=store=confirm=back=candidate=0;
            inside=focused=false;
        }
        const bool isHome=homeCatalog(s.catalog);
        const U rootKey=s.catalog==LUCIA ? ROOT : BARBER_ROOT;
        const U rowCount=s.catalog==LUCIA ? 2 : 3;
        if (!isHome || !s.node || s.route!=LIST_ROUTE || !(s.valid&16) || s.extra) {
            candidate=0;
            focused=false;
            confirm=back=0;
            return MirrorMove::None;
        }
        // 两次连续读到同一节点再认定跳转，过滤节点先于页面更新的过渡帧。
        if (candidate!=s.node || candidateKey!=s.key) {
            candidate=s.node;
            candidateKey=s.key;
            since=now;
            return MirrorMove::None;
        }
        if (now<since+50) return MirrorMove::None;
        const bool storeKey=(s.valid&8) && shopIndex(s.key)<SHOP_COUNT;
        const bool known=(s.valid&8) && (s.key==rootKey || storeKey);
        // 读到明确的其他分类时，不允许按键推断覆盖它。
        if ((s.valid&8) && s.key && !known) {
            focused=false;
            confirm=back=0;
            return MirrorMove::None;
        }
        byKey=known;
        if (!inside) {
            if (known && s.key==rootKey) {
                root=s.node;
            } else if (root && s.node!=root && (known ? storeKey :
                       recent(now,confirm) && s.indexB==0)) {
                store=s.node;
                inside=true;
                ++entered;
                confirm=back=0;
                return MirrorMove::Enter;
            } else if (!known && !recent(now,confirm)) {
                root=s.node;
            }
            // 无分类键时只允许在根列表第一项门店确认。记录确认前的焦点。
            focused=root==s.node && s.indexB==rowCount;
        } else if ((known && s.key==rootKey) ||
                   (!known && s.node==root && s.node!=store && s.indexB==rowCount && recent(now,back))) {
            inside=false;
            root=s.node;
            focused=s.indexB==rowCount;
            ++returned;
            confirm=back=0;
            return MirrorMove::Return;
        }
        return MirrorMove::None;
    }

};
}
