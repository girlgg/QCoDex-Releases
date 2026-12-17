#pragma once
namespace qcodex::lui {
    /// @brief 构造期网格与控件池。仅保存当前 VM 的引用，行列使用原版零基索引。
    inline constexpr char grid_bindings[] = R"lua(
local methods, report, trace = ...
local grids, dirty, failures = {}, {}, {}
local function issue(self, stage, message)
    local detail = stage.." "..tostring(message)
    if #failures < 32 then failures[#failures+1] = detail end
    if not methods.IsClosed(self) then trace(self,"GridError",detail) end
end
local function integer(value)
    assert(type(value)=="number" and value>=0 and value<=2147483647 and value%1==0, "Invalid grid dimension")
    return value
end
-- cod-3c LUIGrid.lua:3033、grid_content.cpp:258。逻辑索引不受首屏缓存容量影响。
local function stride(g)
    if g.vertical then return g.numRows or g.rows end
    return g.numColumns or g.columns
end
local function indexOf(g,x,y)
    if g.vertical then return x*stride(g)+y end
    return y*stride(g)+x
end
-- 首屏最多保留 2048 个槽。跨轴裁剪时最后一行可能只占用部分槽位。
local function active(g)
    local span=math.min(stride(g),g.vertical and g.rows or g.columns)
    local lines=g.vertical and math.min(g.columns,g.numColumns or g.columns) or math.min(g.rows,g.numRows or g.rows)
    if span==0 or lines==0 or g.count==0 then return 0 end
    local full=math.floor(g.count/stride(g))
    local size=math.min(lines,full)*span
    if full<lines then size=size+math.min(span,g.count%stride(g)) end
    return math.min(size,2048)
end
local function retire(child)
    if methods.IsClosed(child) then return end
    if child.RemoveBuiltWidget then child:RemoveBuiltWidget() end
    child:closeTree()
end
local function trim(self,g,size)
    for i=g.slots,size+1,-1 do
        local child=g.built[i]
        g.built[i]=nil
        if child then
            local ok,msg=pcall(retire,child)
            if not ok then issue(self,"close",msg) end
        end
    end
    g.slots=size
end
local function changed(self)
    local g=grids[self]
    if g then dirty[self]=true end
end
local getNum, closeChildren = methods.GetNumChildren, methods.closeChildren
methods.GetNumChildren = function(self)
    local g=grids[self]
    if g then return g.count end
    return getNum(self)
end
methods.closeChildren = function(self)
    local g=grids[self]
    if not g then return closeChildren(self) end
    trim(self,g,0)
    changed(self)
end
methods.GetBuiltChildren = function(self)
    local g=grids[self]
    local result={}
    for i=1,g.slots do
        local child=g.built[i]
        if child and not methods.IsClosed(child) then result[#result+1]=child end
    end
    return result
end
methods.GetPrimaryAxis = function(self) return grids[self].direction end
methods.GetMaxVisibleRows = function(self) return grids[self].rows end
methods.GetMaxVisibleColumns = function(self) return grids[self].columns end
methods.GetNumRows = function(self)
    local g=grids[self]
    return g.numRows or (g.vertical and math.min(g.rows,g.count) or math.ceil(g.count/math.max(1,g.columns)))
end
methods.GetNumColumns = function(self)
    local g=grids[self]
    return g.numColumns or (g.vertical and math.ceil(g.count/math.max(1,g.rows)) or math.min(g.columns,g.count))
end
methods.GetElementAtPosition = function(self,x,y)
    local g=grids[self]
    if x<0 or y<0 or x>=math.min(g.columns,g.numColumns or g.columns)
        or y>=math.min(g.rows,g.numRows or g.rows) then return end
    local child=g.built[y*math.min(g.columns,g.numColumns or g.columns)+x+1]
    if g.vertical then child=g.built[x*math.min(g.rows,g.numRows or g.rows)+y+1] end
    if child and not methods.IsClosed(child) then return child end
end
methods.GetContentIndex = function(self,x,y,options)
    local g=grids[self]
    local i=indexOf(g,x,y)
    if not options or options.relativePosition~=false then
        i=g.vertical and x*g.rows+y or y*g.columns+x
    end
    if g.count>0 then return i%g.count end
end
methods.SetRefreshChild = function(self,fn)
    grids[self].refresh=fn
end
methods.SetNumRows = function(self,n) grids[self].numRows=integer(n) changed(self) end
methods.SetNumColumns = function(self,n) grids[self].numColumns=integer(n) changed(self) end
methods.SetMaxVisibleGridLines = function(self,direction,n)
    local g=grids[self]
    if direction==LUI.DIRECTION.vertical then g.rows=integer(n) else g.columns=integer(n) end
    changed(self)
end
methods.SetNumChildren = function(self,n)
    local g=grids[self]
    g.count=integer(n)
    trace(self,"SetNumChildren",n)
    changed(self)
end
methods.SetGridChildDynamicSize = function(self,enabled) self._dynamicSize=enabled end
methods.RemoveContextualMenuFromElement=function(self)
    self._contextualMenuIsAdded=nil
    trace(self,"RemoveContextualMenuFromElement")
end
methods.RemoveElement=methods.removeElement
methods.getHeight = LAYOUT.GetElementHeight
methods.getWidth = LAYOUT.GetElementWidth
methods.PooledElementAllocated = function(self) self.inUse=true end
methods.PooledElementDeallocated = function(self)
    self.inUse=false
    self:UnsubscribeFromAllModels()
    self:SetDataSource(nil,self._controllerIndex)
end
-- grid_bindings.cpp:864。行测量在刷新后执行，按行列共享测量结果。
local function measure(self,g,axis,idx,child)
    local horizontal=axis==1
    local options=g.options
    local fixed=horizontal and options.columnWidth or (not horizontal and options.rowHeight)
    if fixed and fixed>0 then return fixed end
    local fn
    if horizontal then fn=options.measureColumn else fn=options.measureRow end
    if fn then
        local ok,value=pcall(fn,idx,self)
        if ok and type(value)=="number" and value>=0 and value<math.huge then return value end
        issue(self,"measure",value)
    end
    return math.abs(horizontal and child:getWidth() or child:getHeight())
end
local function offsets(sizes,spacing,last)
    local starts,extent={},0
    for i=0,last do
        starts[i]=extent
        extent=extent+(sizes[i] or 0)
        if i<last then extent=extent+spacing end
    end
    return starts,extent
end
local function align(name)
    if name=="Right" or name=="Bottom" then return 1 end
    if name=="Center" or name=="Middle" then return 0.5 end
    return 0
end
local function layout(self,g,cells)
    local widths,heights={},{}
    local maxX,maxY=-1,-1
    for _,cell in ipairs(cells) do
        local x,y,child=cell.x,cell.y,cell.child
        maxX,maxY=math.max(maxX,x),math.max(maxY,y)
        widths[x]=widths[x] or measure(self,g,1,x,child)
        heights[y]=heights[y] or measure(self,g,2,y,child)
    end
    local o=g.options
    local left,width=offsets(widths,math.max(0,o.spacingX or 0),maxX)
    local top,height=offsets(heights,math.max(0,o.spacingY or 0),maxY)
    local ax,ay=align(o.horizontalAlignment or o.alignment),align(o.verticalAlignment or o.alignment)
    if o.adjustSizeToContent then
        local b=self:GetAnchorsAndPosition()
        if width>0 then self:SetRightAnchor(1-b.leftAnchor) self:SetRight(b.left+width) end
        if height>0 then self:SetBottomAnchor(1-b.topAnchor) self:SetBottom(b.top+height) end
    end
    for _,cell in ipairs(cells) do
        local x,y,child=cell.x,cell.y,cell.child
        local xAnchor,yAnchor=ax,ay
        local l,t=left[x]-width*ax,top[y]-height*ay
        local r,b=l+widths[x],t+heights[y]
        local right,bottom=1-ax,1-ay
        if widths[x]==0 and maxX==0 then xAnchor,right,l,r=0,0,0,0 end
        if heights[y]==0 and maxY==0 then yAnchor,bottom,t,b=0,0,0,0 end
        child:SetAnchorsAndPosition(xAnchor,right,yAnchor,bottom,l,r,t,b)
    end
end
local function bindCell(self,g,i,x,y)
    local child=g.built[i]
    if not child or methods.IsClosed(child) then
        child=g.options.buildChild()
        assert(child~=self and not methods.IsClosed(child),"Invalid grid child")
        self:addElement(child)
        g.built[i]=child
    end
    trace(child,"GridCell",x,y)
    if g.refresh then g.refresh(child,x,y) end
    return child
end
local function populate(self,g)
    local size=active(g)
    if size==2048 and g.count>size and g.rows*g.columns>size then trace(self,"GridLimit",size) end
    trim(self,g,size)
    local cells={}
    local span=math.max(1,math.min(stride(g),g.vertical and g.rows or g.columns))
    for i=1,size do
        if dirty[self] or methods.IsClosed(self) then return end
        local line,cell=math.floor((i-1)/span),(i-1)%span
        local x,y=cell,line
        if g.vertical then x,y=line,cell end
        if indexOf(g,x,y)>=g.count then break end
        local ok,value=pcall(bindCell,self,g,i,x,y)
        if ok then
            cells[#cells+1]={x=x,y=y,child=value}
        else
            issue(self,"cell "..x..","..y,value)
            -- 失败行不在原点重叠显示。保留来源记录，后续刷新可重新构造。
            local child=g.built[i]
            g.built[i]=nil
            if child and not methods.IsClosed(child) then child:closeTree() end
        end
    end
    if not dirty[self] then layout(self,g,cells) end
    g.refreshed=#cells
    trace(self,"RefreshContent",g.count,#cells)
end
local function refresh(self)
    local g=grids[self]
    if not g or not g.options.buildChild or methods.IsClosed(self) then dirty[self]=nil return end
    if g.busy then changed(self) return end
    dirty[self]=nil
    g.busy=true
    local ok,message=pcall(populate,self,g)
    g.busy=false
    if not ok then issue(self,"refresh",message) end
end
methods.RefreshContent=refresh
-- UIDataSourceGrid.SetGridDataSource，原始 DataSource 负责索引、缓存和过滤。
methods.SetGridDataSource=function(self,data)
    local g=grids[self]
    if g.data==data then return end
    if g.subscription then self:UnsubscribeFromModel(g.subscription) g.subscription=nil end
    local controller=g.options.controllerIndex
    for _,child in ipairs(self:GetBuiltChildren()) do child:SetDataSource(nil,controller) end
    g.data=data
    self:SetNumChildren(0)
    if not data then g.refresh=g.options.refreshChild return end
    g.refresh=function(child,x,y)
        child:SetDataSource(data:GetDataSourceAtIndex(self:GetContentIndex(x,y),controller),controller)
    end
    local model=data:GetCountModel(controller)
    local function update()
        if g.data~=data then return end
        self:SetNumChildren(data:GetCountValue(controller))
        refresh(self)
    end
    if model then g.subscription=self:SubscribeToModel(model,update) else update() end
end
-- 选项只在本 VM 内持有，数据源变化不会改写原始 LuaFile。
local function install()
    local create=LUI.UIGrid.new
    local function new(options)
        options=options or {}
        local self=create(options)
        local rows=integer(options.maxVisibleRows or options.numRows or 1)
        local columns=integer(options.maxVisibleColumns or options.numColumns or 1)
        local direction=options.primaryAxis or (columns==1 and rows>1 and LUI.DIRECTION.vertical or LUI.DIRECTION.horizontal)
        local g={options=options,rows=rows,columns=columns,count=0,slots=0,built={},refresh=options.refreshChild,
                 vertical=direction==LUI.DIRECTION.vertical,direction=direction}
        grids[self]=g
        self._controllerIndex=options.controllerIndex
        if options.numRows then self:SetNumRows(options.numRows) end
        if options.numColumns then self:SetNumColumns(options.numColumns) end
        if options.useStencil~=nil then self:setUseStencil(options.useStencil) end
        if options.numChildren then self:SetNumChildren(options.numChildren) end
        if options.dataSource then self:SetGridDataSource(options.dataSource) end
        return self
    end
    LUI.UIGrid.new,LUI.UIGrid.build=new,new
    LUI.UIDataSourceGrid={new=new,build=new}
end
local function drain(final)
    for pass=1,32 do
        if not next(dirty) then break end
        local pending=dirty
        dirty={}
        for self in pairs(pending) do refresh(self) end
    end
    for self in pairs(dirty) do issue(self,"refresh","reentrant grid limit") end
    dirty={}
    if final then
        for self,g in pairs(grids) do
            if not methods.IsClosed(self) then
                report("requested="..g.count.." built="..#self:GetBuiltChildren().." refreshed="..(g.refreshed or 0))
            end
        end
        for _,message in ipairs(failures) do report(message) end
    end
end
return install,drain
)lua";
}
