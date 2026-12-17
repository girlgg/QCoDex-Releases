#pragma once

namespace qcodex::lui {
    /// @brief 随构造 VM 创建模型和持有者。所有表及回调仅在本次受限 Lua 会话内存活。
    inline constexpr char model_bindings[] = R"lua(
local methods, key, trace, describe, number, childKey, notifyKey, modelMT, handleFor, report, input, playlistKey, flushGrids, observe = ...
local nodes, controllers = {}, {}
local writes, deliveries, failed = 0, 0, 0
local failures = {}
local function create(label)
    local handle = handleFor(label)
    nodes[handle] = {children={}, subscriptions={}, path=label}
    return handle
end
local global = create("Global")
local function controller(index)
    assert(type(index) == "number", "Expected controller index")
    if not controllers[index] then controllers[index] = create("Controller["..index.."]") end
    return controllers[index]
end

-- cod-3c models.cpp:678。点分路径逐段使用属性键，哈希引用直接查找子项。
local function child(parent, part, allocate)
    local node = assert(nodes[parent], "Invalid model")
    local hash = key(part)
    local handle = node.children[hash]
    if not handle and allocate then
        handle = create(node.path.."."..describe(part))
        node.children[hash] = handle
    end
    return handle
end
local function path(parent, name, allocate)
    if type(name) == "xhash" then return child(parent, name, allocate) end
    assert(type(name) == "string", "Expected model path")
    for part in (name.."."):gmatch("(.-)%.") do
        assert(#part < 64, "Model path component too long")
        parent = child(parent, part, allocate)
        if not parent then return end
    end
    return parent
end
local function ensure(parent, name) return path(parent, name, true) end
local function resolve(model)
    if type(model) == "xhash" then return ensure(global, model) end
    return model
end
local function read(handle)
    local node = nodes[resolve(handle)]
    if node then return input("Model/"..node.path, node.value, node.listSize) end
end

-- subscription_bindings.cpp:102、model_notifications.cpp:91。登记后才首次通知。
local owners, pending = {}, {}
local function release(entry)
    if not entry or not entry.live then return end
    entry.live = false
    owners[entry.owner][entry] = nil
    entry.callback = nil
end
local function invoke(entry, reason)
    if not entry.live then return end
    local target, handle = entry.target, entry.model
    if entry.source and methods.IsClosed(entry.source) then release(entry) return end
    if target and methods.IsClosed(target) then release(entry) return end
    if target then trace(target, "ModelDispatch", handle, reason, read(handle)) end
    observe(entry)
    local ok, message = pcall(entry.callback, handle, target)
    observe()
    if ok then
        deliveries = deliveries + 1
    else
        failed = failed + 1
        if failed <= 32 then
            failures[failed] = nodes[handle].path.." "..describe(target).." "..describe(message)
        end
        release(entry)
        if target and not methods.IsClosed(target) then
            trace(target, "ModelError", handle, message)
        end
    end
end
local function subscribe(owner, model, callback, target, skip, property)
    model = resolve(model)
    local node = assert(nodes[model], "Expected a UI model")
    assert(type(callback) == "function", "Expected subscription callback")
    local entry = {owner=owner, model=model, callback=callback, target=target, live=true, property=property}
    local held = owners[owner] or {}
    owners[owner] = held
    if property then
        for previous in pairs(held) do
            if previous.property == property and previous.target == target then release(previous) end
        end
    end
    held[entry] = true
    local list = node.subscriptions
    list[#list+1] = entry
    if read(model) ~= nil and not skip then
        invoke(entry, "initial")
    elseif target then
        trace(target, skip and "ModelSkipInitial" or "ModelPending", model)
    end
    return entry
end
local function unsubscribe(owner, entry)
    if owners[owner] and owners[owner][entry] then release(entry) end
end
local function clearSource(owner, target, model)
    model = resolve(model)
    for entry in pairs(owners[owner] or {}) do
        if entry.model == model and entry.target == target then release(entry) end
    end
end
local function clear(owner)
    for entry in pairs(owners[owner] or {}) do release(entry) end
end
local function notify(model)
    local node = nodes[model]
    if not node or node.pending or #node.subscriptions == 0 then return end
    node.pending = true
    pending[#pending+1] = model
end
local function write(handle, value)
    local model = resolve(handle)
    local node = assert(nodes[model], "Invalid model write")
    if value == nil then return end
    if type(value) == "number" then value = number(value) end
    if rawequal(node.value, value) then return end
    writes = writes + 1
    if writes <= 128 then report("write "..node.path.." = "..describe(value)) end
    node.value = value
    notify(model)
end
local function flush()
    while #pending > 0 do
        local model = pending[#pending]
        pending[#pending] = nil
        local node = nodes[model]
        node.pending = false
        for i=#node.subscriptions,1,-1 do
            invoke(node.subscriptions[i], "update")
        end
    end
end
local api = {
    GetGlobalModel=function() return global end, GetModelForController=controller,
    GetModel=function(parent, name) return path(parent, name, false) end, CreateModel=ensure, GetModelValue=read, SetModelValue=write
}
DataModel = {}
for name, fn in pairs(api) do DataModel[name], DataModel[key(name)] = fn, fn end
function WipeGlobalModelsAtPath(name)
    local root = path(global,name)
    if not root then return end
    local stack = {root}
    while #stack > 0 do
        local handle = table.remove(stack)
        local node = nodes[handle]
        if node.value ~= nil then
            node.value = nil
            notify(handle)
        end
        for _, item in pairs(node.children) do stack[#stack+1] = item end
    end
end
local access = {[key("get")]=read, [key("set")]=write, [childKey]=ensure, [notifyKey]=notify}
modelMT.__index = function(self, field)
    if access[field] then return access[field] end
    if type(field) == "string" or type(field) == "xhash" then return path(self, field) end
end

-- ui.SubscriptionsHolder.allocate 及聚合数据源使用同一订阅图。
local holder = {SubscribeToModelInC=subscribe, UnsubscribeFromModel=unsubscribe,
                UnsubscribeFromAllModels=clear, UnsubscribeFromAllModelsWithDataSource=clearSource}
function ConstructSubscriptionsHolder()
    local instance = {}
    for name, fn in pairs(holder) do instance[name] = fn end
    return instance
end
methods.SubscribeToModel = function(self, model, callback, skip)
    trace(self, "SubscribeToModel", model, callback, skip)
    return subscribe(self, model, callback, self, skip)
end
methods.SubscribeToInputTypeModel = function(self, index, callback, skip)
    trace(self, "SubscribeToInputTypeModel", index, callback, skip)
    return subscribe(self, ensure(controller(index), "input.type"), callback, self, skip)
end
methods.UnsubscribeFromModel = unsubscribe
methods.UnsubscribeFromModelWithDataSource = function(self, model)
    clearSource(self, self, model)
end

-- model_property_bindings.cpp:18。位置变化保留原始宽高，缺值不覆盖设计值。
local function bind(property)
    local name = "Bind"..property.."ToModel"
    local function apply(model, element)
        local value = read(model)
        if value == nil then return end
        if property == "Color" then
            if type(value) == "number" then methods.SetRGB(element, value)
            else trace(element, "UnresolvedColor", model, value) end
        elseif property == "X" or property == "Y" then
            local r = methods.GetAnchorsAndPosition(element)
            if property == "X" then
                methods.SetLeft(element, value)
                methods.SetRight(element, value + (r.right - r.left))
            else
                methods.SetTop(element, value)
                methods.SetBottom(element, value + (r.bottom - r.top))
            end
        else
            methods["Set"..property](element, value)
        end
    end
    local function attach(owner, element, model)
        trace(element, name, model)
        return subscribe(owner, model, apply, element, false, property)
    end
    methods[name] = function(self, model) return attach(self, self, model) end
    holder["BindElement"..property.."ToModel"] = attach
end
for _, property in ipairs({"Alpha","Color","Scale","ZRotation","Left","Right","Top","Bottom","X","Y"}) do
    bind(property)
end
-- LUIElement.lua:2231..2393。相对路径属于数据源，不能拼成全局 Model 路径。
local sources, outgoing, incoming = {}, {}, {}
local function unlink(link)
    release(link.subscription)
    outgoing[link.source][link] = nil
    incoming[link.target][link] = nil
end
local function refresh(link)
    release(link.subscription)
    link.subscription = nil
    local target, source = link.target, sources[link.source]
    if methods.IsClosed(target) or methods.IsClosed(link.source) then unlink(link) return end
    local data = source and source.value
    for _, part in ipairs(link.parts) do
        if not data then break end
        data = data[part]
    end
    if not data then
        if link.kind=="grid" then methods.SetGridDataSource(target,nil) end
        if link.kind=="inherit" and sources[target] then methods.SetDataSource(target,nil,source and source.controller) end
        trace(target, "DataSourcePending", link.source, link.path)
    elseif link.kind == "model" then
        local model = data:GetModel(source.controller)
        if model then
            link.subscription = subscribe(target, model, link.callback, target)
            link.subscription.source = link.source
            link.subscription.path = link.path
        else
            trace(target, "DataSourcePending", link.source, link.path)
        end
    elseif link.kind == "grid" then
        methods.SetGridDataSource(target,data)
    elseif link.kind == "inherit" then
        methods.SetDataSource(target, data, source.controller)
    else
        link.callback(data, link.source)
    end
end
local function rebind(link)
    local ok, message = pcall(refresh, link)
    if not ok then trace(link.target, "DataLinkError", link.path, message) end
end
local function connect(kind, target, source, path, callback)
    local parts = {}
    if type(path) == "table" then parts = path
    elseif type(path) == "string" then
        for part in path:gmatch("[^.]+") do parts[#parts+1] = part end
    elseif path ~= nil then parts[1] = path end
    local link = {target=target, source=source, path=path, parts=parts, kind=kind,
                  callback=callback, Unlink=unlink, Refresh=rebind}
    incoming[target] = incoming[target] or {}
    outgoing[source] = outgoing[source] or {}
    if kind == "inherit" or kind == "grid" then
        for previous in pairs(incoming[target]) do
            if previous.kind == kind then unlink(previous) end
        end
    end
    incoming[target][link], outgoing[source][link] = true, true
    rebind(link)
    return link
end
methods.SubscribeToModelThroughElement = function(self, source, path, callback)
    trace(self, "SubscribeToModelThroughElement", source, path, callback)
    return connect("model", self, source, path, callback)
end
methods.SubscribeToDataSourceThroughElement = function(self, source, path, callback)
    return connect("callback", self, source, path, callback)
end
methods.SetGridDataSourceThroughElement = function(self,source,path)
    return connect("grid",self,source,path)
end
methods.SetDataSourceThroughElement = function(self, source, path)
    return connect("inherit", self, source, path)
end
methods.GetDataSource = function(self)
    local source = sources[self]
    if source then return source.value, source.controller end
end
methods.SetDataSource = function(self, data, index)
    trace(self, "SetDataSource", data, index)
    local previous = sources[self]
    if previous and previous.updating then error("Recursive data link") end
    local source = {value=data, controller=index, updating=true}
    sources[self] = source
    self._dataSource, self._dataSourceControllerIndex = data, index
    local links = {}
    for link in pairs(outgoing[self] or {}) do links[#links+1] = link end
    for _, link in ipairs(links) do
        if outgoing[self][link] then rebind(link) end
    end
    for field, inherit in pairs(self._dataInheritance or {}) do
        if inherit and self[field] then methods.SetDataSource(self[field], data, index) end
    end
    source.updating = false
end
methods.UnsubscribeFromAllModels = function(self)
    clear(self)
    for link in pairs(outgoing[self] or {}) do release(link.subscription) end
end
methods.RemoveDataLinks = function(self)
    for link in pairs(outgoing[self] or {}) do unlink(link) end
    for link in pairs(incoming[self] or {}) do unlink(link) end
end
-- 取项函数只公开当前索引。字段在原脚本首次访问时才创建，不推算业务值。
local function indexedSource(name)
    return function(list, index)
        local prefix = name.."."..index.."."
        return setmetatable({}, {__index=function(row, field)
            if type(field) ~= "string" then return end
            local source = LUI.DataSourceInGlobalModel.new(prefix..field)
            row[field] = source
            return source
        end})
    end
end

local function prepare(mouseController)
    -- 列表和选中项交由原脚本读取，预览不填充或清洗服务端记录。
    Lobby[playlistKey] = function(name)
        report("external list: "..name)
    end
    Lobby.GetMaxLobbyMembers = function()
        return DataSources.alwaysLoaded.activeParty.memberMaxCount:GetValue()
    end
    Lobby.GetMaxTeamPlayers = function() return input("Query/Lobby.GetMaxTeamPlayers",nil) end
    Lobby.GetLobbyMemberDataSourceAtIndex = indexedSource
    -- 颜色缺失时保留调用方给出的原始色板。
    COLORBLIND_UTILS = {
        CUSTOM_COLORS={YOU="YOU"}, COLOR_TINTING={NORMAL="NORMAL"},
        GetCustomColorFromColorNameAndColorBlindType=function(controller,role,swatch,tint)
            return swatch
        end
    }
    LUI.IsLastInputMouseNavigation = function(index)
        index = index or mouseController
        return index ~= nil and read(path(controller(index), "input.type")) == 2
    end
    -- 缺值只为布局提供空范围，不写回模型。
    local count = LUI.DataSourceFromList.GetCountValue
    LUI.DataSourceFromList.GetCountValue = function(self, index)
        if self._countDataSource then
            local handle = self:GetCountModel(index)
            if nodes[handle] then nodes[handle].listSize = true end
        end
        local size = count(self, index)
        if size == nil then return 0 end
        if self._countDataSource then
            assert(type(size) == "number" and size >= 0 and size <= 2048 and size == math.floor(size),
                "Expected a list size from 0 to 2048")
        end
        return size
    end
    if mouseController ~= nil then
        -- cod-3c cursor_bindings.cpp:50。仅由实际桌面鼠标输入触发。
        write(ensure(controller(mouseController), "input.type"), 2)
    end
end
local function drain(final)
    -- closeTree 也会关闭子控件。清理两端关系，避免保留已关闭实例的回调。
    if final then
        for owner in pairs(owners) do
            if type(owner) == "userdata" and methods.IsClosed(owner) then clear(owner) end
        end
        for source, links in pairs(outgoing) do
            for link in pairs(links) do
                if methods.IsClosed(source) or methods.IsClosed(link.target) then unlink(link) end
            end
        end
    end
    repeat
        flush()
        flushGrids(false)
    until #pending == 0
    if final then
        flushGrids(true)
        -- 仅发布最终仍有效的订阅，复用池回收前的记录不能用于编辑。
        for _, held in pairs(owners) do
            for entry in pairs(held) do
                if entry.live and (not entry.target or not methods.IsClosed(entry.target)) then
                    local node = nodes[entry.model]
                    observe(entry, "Model/"..node.path, entry.target, entry.property, entry.source, entry.path)
                end
            end
        end
        for _, message in ipairs(failures) do report(message) end
        report(string.format("writes=%d callbacks=%d failed=%d", writes, deliveries, failed))
    end
end
return drain, prepare
)lua";
}
