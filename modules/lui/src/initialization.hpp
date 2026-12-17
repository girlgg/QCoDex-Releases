#pragma once
namespace qcodex::lui {
    /// @brief 在隔离的构造 VM 中驱动原版状态与事件。仅编译程序内置的绑定逻辑。
    inline constexpr char initialization[] = R"lua(
local methods, key, log, flushModels, report, capture = ...
local handlers, tracks, pending, postSetup = {}, {}, {}, {}
local initialized, active = {}, {}
local function attempt(self, fn, ...)
    local ok, result = pcall(fn, ...)
    if not ok then
        log(self, "Initialization", result)
    else
        return result
    end
end

-- LUIElement.lua:1001,1352。字符串和原生哈希使用相同的索引。
for _, name in ipairs({"registerEventHandler", "addEventHandler", "replaceEventHandler"}) do
    local original = methods[name]
    methods[name] = function(self, event, callback, ...)
        original(self, event, callback, ...)
        local h = handlers[self] or {}
        handlers[self] = h
        local id = key(event)
        local list = name == "addEventHandler" and h[id] or {}
        list[#list+1] = callback
        h[id] = list
    end
end
local fenceOwners = {}
methods.deregisterEventHandler = function(self, event)
    if handlers[self] then handlers[self][key(event)] = nil end
end
-- LUIElement.lua:1251、1323，注册与追加共用同一种初始事件。
local function initialEvent(self, event, callback, payload)
    payload = payload or {}
    payload.name = event
    log(self, "InitialEvent", event, payload.fenceState)
    if type(event) == "string" and string.sub(event,1,6) == "fence_" then
        fenceOwners[self] = true
    end
    attempt(self, callback, self, payload)
end
methods.registerAndCallEventHandler = function(self, event, callback, payload)
    methods.registerEventHandler(self, event, callback)
    initialEvent(self, event, callback, payload)
end
methods.addAndCallEventHandler = function(self, event, callback, payload)
    methods.addEventHandler(self, event, callback)
    -- 只主动分发界面焦点，计时器、服务刷新等等待实际事件。
    if key(event) == key("gain_focus") then initialEvent(self, event, callback, payload) end
end
methods.SetNoWrap = function(self, value) self._noWrap = value end
methods.isInFocus = function(self) return self.focused == true end
local setup = methods.SetPostSetupFunc
methods.SetPostSetupFunc = function(self, fn)
    setup(self, fn)
    postSetup[self] = fn
end
local register = methods.RegisterAnimationSequence
methods.RegisterAnimationSequence = function(self, name, frames, children)
    register(self, name, frames, children)
    local map = tracks[self] or {}
    tracks[self] = map
    map[key(name)] = {frames, children, name, capture(self,name,0,"registered")}
end
local setters = {
    Alpha="SetAlpha", RGB="SetRGB", Scale="SetScale", Z_Rotation="SetZRotation",
    Left="SetLeft", Right="SetRight", Top="SetTop", Bottom="SetBottom",
    Left_Anchor="SetLeftAnchor", Right_Anchor="SetRightAnchor",
    Top_Anchor="SetTopAnchor", Bottom_Anchor="SetBottomAnchor",
    Material="setImage", Text="setText", Visibility="SetVisibility",
    U_Min="SetUMin", U_Max="SetUMax", V_Min="SetVMin", V_Max="SetVMax",
    Text_Style_Horizontal_Alignment="SetAlignment", Text_Style_Vertical_Alignment="SetVerticalAlignment",
    Brightness="SetBrightness", ScrollingOverlayAlpha="SetScrollingOverlayAlpha",
    Blend_Mode="SetBlendMode", Text_Size="SetFontSize", Text_Style_Font="SetFont", Tracking="SetFontTracking"
}
-- sequence_bindings.cpp:447。逐条解码轨道上的打包关键帧。
local function stride(header)
    local flags = type(header) == "table" and header.flags or 0
    return 3 + bit.band(flags, 1) + bit.band(bit.rshift(flags, 1), 1)
end
-- cod-3c LUIElement.lua:1428. 只更新已有字段，不改变后续关键帧的偏移。
local function setField(frames, index, field, value)
    local pos = 1
    for i=2,index do
        if not frames[pos] then return end
        pos = pos + stride(frames[pos])
    end
    local header = frames[pos]
    if not header then return end
    if field == 1 then
        if type(header) == "table" then header.property = value else frames[pos] = value end
    elseif field == 3 or field == 4 then
        frames[pos+field-2] = value
    elseif type(header) == "table" then
        if field == 5 and bit.band(header.flags,1) ~= 0 then frames[pos+3] = value end
        if field == 6 and bit.band(header.flags,2) ~= 0 then frames[pos+stride(header)-1] = value end
    end
end
-- 只收集已在构造中触发的 UI 写入，不保留可在播放时调用的 Lua 函数。
local delays, sprites = {}, {}
local now=0
local context, tabFocus
local function within(ctx, self, fn, ...)
    local previous=context
    context=ctx
    local value=attempt(self,fn,...)
    context=previous
    return value
end
local function record(ctx, target, prop, value, start, span, easing, complete, discrete)
    local index=capture(ctx.clip,target,prop,value,start-ctx.origin,span,easing,complete,discrete,
        ctx.child,ctx.begin-ctx.origin,ctx.period,ctx.limit)
    if ctx.cycle and index then ctx.cycle[#ctx.cycle+1]=index end
end
local wait = methods.Wait
methods.Wait = function(self, duration, ...)
    local handle = wait(self, duration, ...)
    delays[handle] = math.max(0,duration)
    if duration>0 and type(self._frames)=="table" then
        sprites[self]={handle,context,now}
    end
    return handle
end
-- 构造快照只求关键帧终点。相同属性串行，其他轨道并行，后发序列替换旧轨道。
local count, queue, versions = 0, {}, {}
local function schedule(time, fn)
    if count >= 4096 or time ~= time or time > 60000 then
        error("Initialization timeline limit")
    end
    count = count + 1
    queue[#queue+1] = {time=time, order=count, apply=fn}
end
-- 直接调用布局 setter 与打包序列共用每个实例的属性版本。
-- 组合调用先由原绑定校验并记录。到期时只提交未被后续写入替代的分量。
local originalSetters = {}
local function bindTween(name, properties)
    local original = methods[name]
    originalSetters[name] = original
    methods[name] = function(self, ...)
        local values = {...}
        local duration = tonumber(values[#properties+1]) or 0
        local current = versions[self]
        if context and duration <= 0 then
            for i,prop in ipairs(properties) do
                record(context,self,prop,values[i],now,0)
            end
        end
        local result = original(self, ...)
        if not current and duration <= 0 then return result end
        if not current then
            current = {}
            versions[self] = current
        end
        for _, prop in ipairs(properties) do
            current[prop] = duration > 0 and values or nil
        end
        if duration > 0 then
            local ctx=context or {clip=capture(self,name,now,"direct"),origin=now,begin=now}
            if context and not result then
                result={}
                delays[result]=duration
            end
            for i,prop in ipairs(properties) do
                record(ctx,self,prop,values[i],now,duration,values[#properties+2])
            end
            schedule(now+duration, function()
                if methods.IsClosed(self) then return end
                for i, prop in ipairs(properties) do
                    if current[prop] == values then
                        current[prop] = nil
                        local value = values[i]
                        if #properties > 1 and i <= 4 and type(value) == "boolean" then
                            value = value and 1 or 0
                        end
                        log(self, "DirectKeyframe", prop, value, now)
                        local apply = #properties == 1 and original or originalSetters[setters[prop]]
                        attempt(self, apply, self, value, 0)
                    end
                end
            end)
        end
        return result
    end
end
local bounds = {"Left_Anchor","Right_Anchor","Top_Anchor","Bottom_Anchor","Left","Right","Top","Bottom"}
for _, prop in ipairs(bounds) do bindTween(setters[prop], {prop}) end
bindTween("SetAnchors", {"Left_Anchor","Right_Anchor","Top_Anchor","Bottom_Anchor"})
bindTween("SetAnchorsAndPosition", bounds)
for _, prop in ipairs({"Brightness","ScrollingOverlayAlpha","Alpha","RGB","Scale","Z_Rotation","Material","Text","U_Min","U_Max","V_Min","V_Max"}) do
    bindTween(setters[prop], {prop})
end
bindTween("SetRGBFromInt", {"RGB"})
bindTween("SetRGBFromTable", {"RGB"})
local visibility,visible=methods.SetVisibility,methods.SetVisible
originalSetters.SetVisibility=visibility
methods.SetVisibility=function(self,value,...)
    if context then record(context,self,"Visibility",value,now,0) end
    return visibility(self,value,...)
end
methods.SetVisible=function(self,value,...)
    if context then record(context,self,"Visibility",value and 0 or 1,now,0) end
    return visible(self,value,...)
end

local function earlier(a,b)
    return a.time < b.time or (a.time == b.time and a.order < b.order)
end
-- FlowManager.lua 的更新点。Fencing.lua 在执行回调前出队，单个失败后可继续处理其余项。
local function flushUpdates()
    flushModels()
    if not next(fenceOwners) then return end
    for owner in pairs(fenceOwners) do
        if methods.IsClosed(owner) then
            LUI.DeferredFence.DetachAll(owner)
            fenceOwners[owner] = nil
        end
    end
    for retry = 1, 32 do
        local ok, err = pcall(LUI.DeferredFence.DeferredFenceUpdate)
        if ok then
            flushModels()
            return
        end
        report(tostring(err))
    end
    report("update retry limit reached")
end
local function finish()
    flushUpdates()
    while #queue > 0 do
        local nextEvent = 1
        for i=2,#queue do
            if earlier(queue[i],queue[nextEvent]) then nextEvent = i end
        end
        local event = queue[nextEvent]
        queue[nextEvent] = queue[#queue]
        queue[#queue] = nil
        now = event.time
        event.apply()
        flushUpdates()
    end
end
local function stepsFrom(self, steps, index, ctx)
    while index <= #steps do
        local wait = within(ctx,self,steps[index])
        index = index + 1
        if wait then
            local delay = delays[wait]
            if delay then
                capture(ctx.clip,"duration",now+delay-ctx.origin)
                schedule(now+delay, function()
                    if not methods.IsClosed(self) then
                        ctx.child=true
                        stepsFrom(self, steps, index, ctx)
                    end
                end)
            else
                log(self, "UnsupportedKeyframe", "step")
            end
            return
        end
    end
    -- PlayNextSequenceStep 仅在多步序列末尾回绕。记录一个周期，不再调度相同的闭包。
    if ctx.cycle and now>ctx.begin then
        for _,index in ipairs(ctx.cycle) do
            capture(ctx.clip,"cycle",index,now-ctx.begin,ctx.limit)
        end
    end
end
local function play(self, track, inspect, looping, limit)
    local clocks = {}
    local frames, children = track[1], track[2]
    local clip=track[4]
    if not inspect then
        clip=context and context.clip or capture(self,track[3],now,looping and "loop" or "play",track[4])
        if context then capture(track[4],"nested") end
        if tabFocus then capture(clip,"tab") end
        track.played=true
    end
    local ctx={clip=clip,origin=context and context.origin or now,begin=now,child=context~=nil,
        limit=tonumber(limit) or -1}
    if type(frames[1]) == "table" and type(frames[1][1]) == "function" then
        if inspect then return end
        for _, steps in ipairs(frames) do
            stepsFrom(self, steps, 1, {clip=clip,origin=ctx.origin,begin=now,child=ctx.child,
                cycle=looping and #steps>1 and {} or nil,limit=ctx.limit})
        end
        return
    end
    -- cod-3c SequenceLoader 对同一目标属性串行排队，独立属性各有周期。
    local periods={}
    if looping then
        local j,n=1,1
        while j<=#frames do
            local h=frames[j]
            local f=type(h)=="table" and h.flags or 0
            local p=type(h)=="table" and h.property or h
            local t=self
            if bit.band(f,2)~=0 then t=frames[j+stride(h)-1]
            elseif children then t=children[n] end
            if type(t)=="string" or type(t)=="xhash" then t=self[t] end
            if t and p then
                periods[t]=periods[t] or {}
                periods[t][p]=(periods[t][p] or 0)+math.max(0,tonumber(frames[j+2]) or 0)
            end
            j,n=j+stride(h),n+1
        end
    end
    local i, ordinal = 1, 1
    while i <= #frames do
        local header, value, duration = frames[i], frames[i+1], frames[i+2]
        local prop, flags = header, 0
        if type(header) == "table" then prop, flags = header.property, header.flags end
        i = i + 3
        local complete, target = nil, self
        if bit.band(flags,1) ~= 0 then complete, i = frames[i], i+1 end
        if bit.band(flags,2) ~= 0 then
            target, i = frames[i], i+1
        elseif children then
            target = children[ordinal]
        end
        if type(target) == "string" or type(target) == "xhash" then
            target = self[target]
        end
        local setter = setters[prop]
        if not inspect and prop == "RGB" and type(value) == "xhash" then
            local color = DataModel.GetModelValue(value)
            if type(color) == "number" then value = color end
        end
        local span=math.max(0,tonumber(duration) or 0)
        local easing=type(header)=="table" and header.easing or nil
        if target and prop then
            local offsets=clocks[target] or {}
            if inspect then clocks[target]=offsets end
            local start=offsets[prop] or now
            ctx.period=periods[target] and periods[target][prop]
            record(ctx,target,prop,value,start,span,easing,complete~=nil)
            if inspect then offsets[prop]=start+span end
        end
        if inspect then
            -- 仅解析尚未运行的打包记录，不执行 setter、回调或模型查询。
        elseif prop == "RGB" and type(value) == "xhash" then
            -- 未取得实际颜色时保留模型引用，不能把哈希当成整数颜色。
            log(self, "UnresolvedColor", value)
        elseif setter and target and value ~= nil then
            log(self, "Keyframe", prop, value, duration)
            local timeline = clocks[target] or {}
            local current = versions[target] or {}
            clocks[target], versions[target] = timeline, current
            if not timeline[prop] then current[prop] = clocks end
            timeline[prop] = (timeline[prop] or now) + math.max(0,tonumber(duration) or 0)
            local function apply()
                if current[prop] ~= clocks or self:IsClosed() then return end
                attempt(self, originalSetters[setter] or methods[setter], target, value, 0)
                if type(complete) == "function" then
                    within({clip=clip, origin=ctx.origin, begin=now, child=true}, self, complete, target)
                end
            end
            if timeline[prop] == now then apply() else schedule(timeline[prop], apply) end
        else
            log(self, "UnsupportedKeyframe", prop, value)
        end
        ordinal = ordinal + 1
    end
end
local animate = methods.AnimateSequence
local function run(self, name, looping, limit)
    local id = key(name)
    local track = tracks[self] and tracks[self][id]
    local fn = self._sequences and self._sequences[id]
    if active[self] == id then return end
    local previous = active[self]
    active[self] = id
    if track then
        attempt(self, play, self, track, false, looping, limit)
    elseif type(fn) == "function" then
        attempt(self, fn, self)
    end
    active[self] = previous
end
methods.AnimateSequence = function(self, name, ...)
    animate(self, name, ...)
    if initialized[self] or tracks[self] then
        run(self, name)
    else
        local queue = pending[self] or {}
        pending[self] = queue
        queue[#queue+1] = {name,tabFocus}
    end
end
local animateLoop=methods.AnimateLoop
methods.AnimateLoop=function(self,name,reversed,limit)
    animateLoop(self,name,reversed,limit)
    if tracks[self] then run(self,name,true,limit) end
end
-- SpriteElement 由原版 Wait 驱动。提取已启动的正向帧表，不调用任意 Wait 回调。
local function sprite(self,entry)
    local handle,ctx=entry[1],entry[2]
    if methods.IsClosed(self) or self._paused or self._animComplete or type(handle.onComplete)~="function" then return end
    local sheet=self.SpriteSheet
    local frames,first,last=self._frames,self._startingFrame,self._endingFrame
    local delay=delays[handle]
    if not sheet or type(first)~="number" or type(last)~="number" or first<1 or last>#frames
        or last<=first or last-first>=1024 or self._currentFrame~=first+1 then return end
    local duration=delay*(last-first+1)
    if not (duration>0 and duration<=60000) then return end
    local begin=entry[3]
    local clip=ctx and ctx.clip or capture(self,"SpriteSheet",begin,"sprite")
    local spriteCtx={clip=clip,origin=ctx and ctx.origin or begin,begin=begin,child=ctx~=nil,
        period=self._looping and duration or nil,limit=-1}
    for i=first,last do
        local frame=frames[i]
        local time=begin+(i-first)*delay
        record(spriteCtx,sheet,"U_Min",frame.uMin,time,0,nil,true,true)
        record(spriteCtx,sheet,"U_Max",frame.uMax,time,0,nil,true,true)
        record(spriteCtx,sheet,"V_Min",frame.vMin,time,0,nil,true,true)
        record(spriteCtx,sheet,"V_Max",frame.vMax,time,0,nil,true,true)
    end
    capture(clip,"duration",begin+duration-spriteCtx.origin)
end
local aliases = {__index=function(t, name) return rawget(t, key(name)) end}
local requested = {}
local setState = methods.SetState
local function state(self, controller, event, explicit, force)
    if not self.__states then return end
    local id = key("DefaultState")
    for _, row in ipairs(self.__stateConditions or {}) do
        local predicate = row[key("condition")]
        if not predicate or attempt(self, predicate, self, controller, event) then
            id = row[key("stateName")] or id
            break
        end
    end
    if explicit then id = key(explicit) end
    if not self.__states[id] then id = key("DefaultState") end
    if self._currentAnimationState == id and not force then return end
    local fn = self.__states[id]
    if fn then
        fn(self, controller)
        if self._sequences then setmetatable(self._sequences, aliases) end
        if self._sequenceLengths then setmetatable(self._sequenceLengths, aliases) end
        self._currentAnimationState = id
        run(self, "DefaultSequence")
        if self.focused then run(self, "Focused") end
    end
end
methods.SetState = function(self, controller, id, force)
    setState(self, controller, id, force)
    if initialized[self] then
        attempt(self, state, self, controller, nil, id, force)
    else
        requested[self] = id
    end
end
local update = methods.UpdateAnimationState
methods.UpdateAnimationState = function(self, event, force)
    update(self, event, force)
    if initialized[self] then
        attempt(self, state, self, event and event.controllerIndex or self._controllerIndex, event, nil, force)
    else
        requested[self] = nil
    end
end
local process = methods.processEvent
local function dispatch(self, event)
    local list = handlers[self] and handlers[self][key(event.name)]
    if list then
        log(self, "Dispatch", event.name, event.index)
        for _, callback in ipairs(list) do
            if attempt(self, callback, self, event) then return true end
        end
    end
end
methods.processEvent = function(self, event, ...)
    if initialized[self] and type(event) == "table" and event.name then
        return dispatch(self, event)
    end
    return process(self, event, ...)
end
local function bindFocus(ACTIONS)
    local function focus(self, id, value)
        local target = self[id]
        if target and not methods.IsClosed(target) then
            target.focused = value
            log(target, "Focus", id, value)
        end
    end
    ACTIONS.GainFocusByElement = function(target)
        if target and not methods.IsClosed(target) then
            target.focused = true
            log(target, "Focus", target.id, true)
        end
    end
    ACTIONS.GainFocus = function(self, id) focus(self, id, true) end
    ACTIONS.LoseFocus = function(self, id) focus(self, id, false) end
end
return bindFocus, flushUpdates, function(self, controller, selected)
    if not self then
        finish()
        flushModels(true)
        for owner,entry in pairs(sprites) do attempt(owner,sprite,owner,entry) end
        for owner,map in pairs(tracks) do
            if not methods.IsClosed(owner) then
                for _,track in pairs(map) do
                    if not track.played then pcall(play,owner,track,true) end
                end
            end
        end
        return
    end
    if not LUI.UIElement.SetSequenceField then LUI.UIElement.SetSequenceField = setField end
    initialized[self] = true
    attempt(self, state, self, controller, nil, requested[self])
    for _, request in ipairs(pending[self] or {}) do
        tabFocus=request[2]
        if key(request[1]) ~= key("DefaultSequence") then run(self, request[1]) end
        tabFocus=nil
    end
    if postSetup[self] then attempt(self, postSetup[self], self, controller) end
    if selected ~= nil then
        tabFocus=true
        dispatch(self, {name="focus_tab", controllerIndex=controller, index=selected, playSound=false})
        tabFocus=nil
    end
end
)lua";
}
