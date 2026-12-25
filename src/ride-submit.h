#pragma once

Cell cancellationFor{}, cancellingService{};

void cancelRide(Cell now, const char* reason, const char* message = nullptr) {
    pauseMonitor::pending = 0;
    orderProbe::search = {};
    trace(now,"ride skipped: %s",reason);
    showNotification(message ? message :
        ui::text("未叫车 · 请检查目的地和服务状态","Ride skipped · Check destination and service"));
}

void scriptCallFailed(Cell now) {
    pauseMonitor::pending = 0;
    pauseMonitor::stopping = true;
    trace(now,"ride script call failed");
    showNotification(ui::text("叫车脚本异常 · 已停用至重启","Ride script failed · Disabled until restart"));
}

void replaceRide(Cell now, Cell sent, Cell service, const orderProbe::Snapshot& state) {
    if (cancellationFor == sent) return;
    // 游戏还在派车时，取消入口需要等车辆引用建立。
    if ((state.kind == 1 || state.kind == 2) && state.status == 2 && state.state == 1 && !state.vehicle) return;
    if (!rideInput::awaitingPickup(state.kind,state.status,state.state,state.vehicle)) {
        return cancelRide(now,"order cannot be replaced",
            ui::text("当前订单仍在进行 · 请在手机内处理","Ride in progress · Use the phone"));
    }
    // App 确认取消走 slot 9，参数 1。该分支安排原版取消状态，后续帧才清空对象。
    const Cell args[]{service, 1};
    Cell result{};
    const BOOL called = runtime::callScript(0x0E8E47D1,0x3E54B3,args,2,&result,1);
    trace(now,"ride cancel call=%d result=%u",int(called),U(result));
    if (!called) return scriptCallFailed(now);
    if (U(result) != 1) return cancelRide(now,"game rejected cancellation");
    cancellingService = service;
    cancellationFor = sent;
}

void submitRide(Cell now, Cell sent) {
    // 等待原版清理订单期间限频读取，不持续调用脚本或查询坐标。
    static Cell checkedRequest{}, nextCheck{};
    if (checkedRequest == sent && now < nextCheck) return;
    checkedRequest = sent;
    nextCheck = now + 100;

    const Cell service = orderProbe::object;
    orderProbe::Snapshot state{};
    if (!orderProbe::valid(service,state) || (cancellationFor == sent && service != cancellingService))
        return cancelRide(now,"service changed");

    const bool idle = rideInput::idle(state.request,state.status==1 ? 0 : state.status,state.state,state.vehicle);
    if (!idle && cancellationFor == sent) return;
    if (!checkHost()) return cancelRide(now,"unsupported host");
    // 先检查新单资格，避免受限时取消已有接驾订单。
    const auto reason = availability::check(now,&state,true);
    if (reason == availability::Reason::Suspended)
        return cancelRide(now,"suspended",ui::text("坐我行 · 暂被停用","RydeMe · Suspended"));
    if (reason == availability::Reason::Busy)
        return cancelRide(now,"busy",ui::text("当前行程尚未结束","Ride in progress"));
    if (reason != availability::Reason::Available)
        return cancelRide(now,"restricted",ui::text("坐我行 · 暂时无法使用","RydeMe · Temporarily unavailable"));
    const bool active = U(headlights::call(ACTIVE)[0])!=0;
    const auto point = active ? headlights::call(COORDS) : headlights::Pair{};
    if (!rideInput::validPoint(active,point) || pauseMonitor::destination!=pauseMonitor::waypoint())
        return cancelRide(now,"waypoint missing or changed");
    if (!idle) return replaceRide(now,sent,service,state);
    if (rideInput::consume(pauseMonitor::pending,true) != sent) return;

    // 0e8e47d1:2698a4 原生入口自行报价。失败不重试，避免重复提交。
    const auto args = rideInput::orderArgs(service,point);
    Cell result{};
    const auto outcome = rideInput::submit(runtime::callScript,args,result);
    trace(now,"ride call=%d result=%u",outcome!=rideInput::Outcome::Failed,U(result));
    if (outcome==rideInput::Outcome::Failed) return scriptCallFailed(now);
    availability::observeUntil = now + 10000;
    availability::nextPoll = 0;
    availability::havePrevious = false;
    showNotification(outcome==rideInput::Outcome::Submitted ? ui::text("已提交普通叫车请求","Standard ride requested") :
        ui::text("叫车请求未获确认","Ride request not confirmed"));
}
