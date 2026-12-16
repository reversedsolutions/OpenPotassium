
--!nonstrict

declare Instance: {
	new: (className: string, parent: Instance?) -> Instance,
}
--!nonstrict

type Function = (...any) -> ...any
type Dictionary = { [any]: any }
type Connection = RBXScriptConnection

type HttpRequest = {
	Url: string,
	Method: string?,
	Body: string?,
	Headers: { [string]: any }?,
	Cookies: { [string]: any }?,
}

type HttpResponse = {
	Body: string,
	StatusCode: number,
	StatusMessage: string,
	Success: boolean,
	Headers: { [string]: any },
}

type ArgumentInfo = { [string]: any }
type SignalWhitelistInfo = { Parent: string, Event: string }
type RegexMatch = { [any]: any }

declare extern type DrawingObject with
	Visible: boolean
	ZIndex: number
	Transparency: number
	Color: Color3
	function Destroy(self): ()
	function Remove(self): ()
end

declare extern type DrawingLine extends DrawingObject with
	From: Vector2
	To: Vector2
	Thickness: number
end

declare extern type DrawingCircle extends DrawingObject with
	Position: Vector2
	Radius: number
	Thickness: number
	Filled: boolean
	NumSides: number
end

declare extern type DrawingSquare extends DrawingObject with
	Position: Vector2
	Size: Vector2
	Thickness: number
	Filled: boolean
end

declare extern type DrawingText extends DrawingObject with
	Text: string
	Size: number
	Center: boolean
	Outline: boolean
	OutlineColor: Color3
	Position: Vector2
	Font: number
	TextBounds: Vector2
end

declare extern type DrawingImage extends DrawingObject with
	Data: string
	Size: Vector2
	Position: Vector2
	Rounding: number
end

declare extern type DrawingTriangle extends DrawingObject with
	PointA: Vector2
	PointB: Vector2
	PointC: Vector2
	Thickness: number
	Filled: boolean
end

declare extern type DrawingQuad extends DrawingObject with
	PointA: Vector2
	PointB: Vector2
	PointC: Vector2
	PointD: Vector2
	Thickness: number
	Filled: boolean
end

declare extern type DrawingFont extends DrawingObject with
	Data: string
end

declare extern type DrawingShader extends DrawingObject with
	Vertex: string
	Pixel: string
	Position: Vector2
	Size: Vector2
	function Create(self): ()
end

declare extern type Regex with
	function Match(self, contents: string): RegexMatch
	function MatchMany(self, contents: string): { RegexMatch }
	function Replace(self, contents: string, replacement: string): string
end

declare extern type WebSocket with
	OnMessage: RBXScriptSignal
	OnClose: RBXScriptSignal
	function Send(self, message: string): ()
	function Close(self): ()
end

declare extern type PsmConnection with
	function Disconnect(self): ()
end

declare extern type PsmSignal with
	function Connect(self, callback: Function): PsmConnection
	function Once(self, callback: Function): PsmConnection
	function Wait(self): (...any)
	function Fire(self, ...: any): ()
end

declare extern type RakNetPacket with
	PacketId: number
	Size: number
	Priority: number
	AsBuffer: buffer
	AsArray: { any }
	AsString: string
	Reliability: number
	OrderingChannel: number
	function SetData(self, data: buffer | { any } | string | { number }): ()
	function Block(self): ()
end

declare crypt: {
	base64decode: (data: string) -> string,
	base64encode: (data: string) -> string,
	decrypt: (data: string, key: string, iv: string, mode: string) -> string,
	encrypt: (data: string, key: string, iv: string?, mode: string?) -> (string, string),
	generatebytes: (amount: number) -> string,
	generatekey: (keylength: number?) -> string,
	hash: (data: string, algorithm: string) -> string,
	hmac: (key: string, data: string, algorithm: string) -> string,
	lz4compress: (data: string) -> string,
	lz4decompress: (data: string, originallength: number) -> string,
	random: (amount: number) -> string,
}

declare cache: {
	invalidate: (instance: Instance) -> (),
	iscached: (instance: Instance) -> boolean,
	replace: (target: Instance, replacement: Instance) -> (),
}

declare debug: {
	traceback: (message: string?, level: number?) -> string,
	info: (...any) -> ...any,
	profilebegin: (label: string) -> (),
	profileend: () -> (),
	setmemorycategory: (tag: string) -> (),
	resetmemorycategory: () -> (),
	getcallstack: (offset: number) -> { any },
	getconstant: (func: Function | number, index: number) -> any,
	getconstants: (func: Function | number) -> { any },
	getinfo: (func: Function | number, what: string?) -> { [string]: any },
	getproto: (func: Function | number, index: number, active: boolean?) -> Function | { Function },
	getprotos: (func: Function | number) -> { Function },
	getregistry: () -> { [any]: any },
	getsafeenv: (object: Function | { [any]: any } | thread) -> any,
	getstack: (level: number, index: number?) -> any,
	getupvalue: (func: Function | number, index: number) -> any,
	getupvalues: (func: Function | number) -> { any },
	isvalidlevel: (level: number) -> boolean,
	setconstant: (func: Function | number, index: number, replacement: any) -> (),
	setinfo: (func: Function, info: { [string]: any }) -> (),
	setname: (func: Function | number, name: string) -> (),
	setsafeenv: (object: Function | { [any]: any } | thread | boolean, safe: boolean?) -> (),
	setstack: (level: number, index: number, replacement: any) -> (),
	setupvalue: (func: Function | number, index: number, replacement: any) -> (),
}

declare Drawing: {
	new: (("Line") -> DrawingLine)
		& (("Circle") -> DrawingCircle)
		& (("Square") -> DrawingSquare)
		& (("Text") -> DrawingText)
		& (("Image") -> DrawingImage)
		& (("Triangle") -> DrawingTriangle)
		& (("Quad") -> DrawingQuad)
		& (("Font") -> DrawingFont)
		& (("Shader") -> DrawingShader)
		& ((string) -> DrawingObject),
	Fonts: { UI: number, System: number, Plex: number, Monospace: number },
}

declare DrawingImmediate: {
	GetPaint: (zIndex: number) -> PsmSignal,
	Line: (from: Vector2, to: Vector2, color: Color3, opacity: number, thickness: number) -> (),
	Circle: (center: Vector2, radius: number, color: Color3, opacity: number, num_sides: number, thickness: number) -> (),
	FilledCircle: (center: Vector2, radius: number, color: Color3, num_sides: number, opacity: number) -> (),
	Triangle: (point_a: Vector2, point_b: Vector2, point_c: Vector2, color: Color3, opacity: number, thickness: number) -> (),
	FilledTriangle: (point_a: Vector2, point_b: Vector2, point_c: Vector2, color: Color3, opacity: number) -> (),
	Rectangle: (top_left: Vector2, size: Vector2, color: Color3, opacity: number, rounding: number, thickness: number) -> (),
	FilledRectangle: (top_left: Vector2, size: Vector2, color: Color3, opacity: number, rounding: number) -> (),
	Quad: (point_a: Vector2, point_b: Vector2, point_c: Vector2, point_d: Vector2, color: Color3, opacity: number, thickness: number) -> (),
}

declare Regex: {
	new: (pattern: string) -> Regex,
	Escape: (contents: string) -> string,
}

declare WebSocket: {
	connect: (url: string) -> WebSocket,
	new: (url: string) -> WebSocket,
}

declare PsmSignal: { new: () -> PsmSignal }
declare Signal: { new: () -> PsmSignal }

declare oth: {
	get_original_thread: () -> thread,
	get_root_callback: () -> Function,
	hook: (target: Function, hook: Function) -> (),
	is_hook_thread: () -> boolean,
	unhook: (target: Function) -> (),
}

declare raknet: {
	add_receive_hook: (callback: (packet: RakNetPacket) -> ()) -> (),
	add_send_hook: (callback: (packet: RakNetPacket) -> ()) -> (),
	remove_receive_hook: (callback: Function) -> (),
	remove_send_hook: (callback: Function) -> (),
	send: (packet: buffer | { any } | string, priority: number, reliability: number, orderingChannel: number) -> (),
}

declare function create_comm_channel(): (number, BindableEvent)
declare function get_comm_channel(id: number): BindableEvent
declare function getactors(): { Actor }
declare function getactorthreads(): { any }
declare function getdeletedactors(): { Actor }
declare function is_parallel(): boolean
declare function run_on_actor(actor: Actor, script: string, ...: any): ()
declare function run_on_thread(thread: thread, script: string, ...: any): ()

declare function getfunctionhash(func: Function): string
declare function hookfunction(target: Function, hook: Function): Function
declare function iscclosure(func: Function): boolean
declare function isexecutorclosure(func: Function): boolean
declare function isfunctionhooked(target: Function): boolean
declare function islclosure(func: Function): boolean
declare function isnewcclosure(func: Function): boolean
declare function isourthread(thread: thread): boolean
declare function loadstring(source: string, chunkname: string?): (Function?, string?)
declare function newcclosure(func: Function, name: string?): Function
declare function newlclosure(func: Function, name: string?): Function
declare function restorefunction(target: Function): Function
declare function setstackhidden(func: Function | number, hidden: boolean): ()

declare function rconsoleclear(): ()
declare function rconsolecreate(): ()
declare function rconsoledestroy(): ()
declare function rconsoleerror(text: string): ()
declare function rconsoleinfo(text: string): ()
declare function rconsoleinput(): string
declare function rconsoleprint(text: string): ()
declare function rconsolesettitle(title: string): ()
declare function rconsolewarn(text: string): ()

declare function filtergc(filterType: string, filterOptions: { [any]: any }, filterOne: boolean): { any } | any
declare function getgc(includeTables: boolean?): { any }
declare function getgenv(): { [any]: any }
declare function getreg(): { [any]: any }
declare function getrenv(): { [any]: any }
declare function getsenv(script: Script): { [any]: any }?
declare function gettenv(thread: thread?): { [any]: any }

declare function appendfile(file: string, contents: string): ()
declare function delfile(file: string): ()
declare function delfolder(path: string): ()
declare function dofile(file: string): ()
declare function isfile(path: string): boolean
declare function isfolder(path: string): boolean
declare function listfiles(path: string): { string }
declare function loadfile(file: string, chunkname: string?): (Function?, string?)
declare function makefolder(path: string): ()
declare function readfile(file: string): string
declare function writefile(file: string, contents: string): ()

declare function isrbxactive(): boolean
declare function keypress(keycode: number): ()
declare function keyrelease(keycode: number): ()
declare function keytap(keycode: number): ()
declare function mouse1click(): ()
declare function mouse1press(): ()
declare function mouse1release(): ()
declare function mouse2click(): ()
declare function mouse2press(): ()
declare function mouse2release(): ()
declare function mousemoveabs(x: number, y: number): ()
declare function mousemoverel(x: number, y: number): ()
declare function mousescroll(scroll: number): ()

declare function fireclickdetector(clickdetector: ClickDetector, distance: number?, signal: string?): ()
declare function fireproximityprompt(proximityprompt: ProximityPrompt): ()
declare function firetouchinterest(source: Instance, target: Instance, touch: boolean): ()
declare function getcallbackvalue(instance: Instance, property: string): Function?
declare function getcustomasset(filepath: string): string
declare function gethui(): Instance
declare function getinstances(): { Instance }
declare function getnilinstances(): { Instance }
declare function getrendersteppedlist(): { Function }

declare function getnamecallmethod(): string?
declare function getrawmetatable(object: any): { [any]: any }?
declare function hookmetamethod(object: Instance | { [any]: any } | any, method: string, hook: Function): Function?
declare function isreadonly(t: { [any]: any }): boolean
declare function makereadonly(t: { [any]: any }): ()
declare function makewritable(t: { [any]: any }): ()
declare function setnamecallmethod(method: string): ()
declare function setrawmetatable(object: any, meta: { [any]: any }): any
declare function setreadonly(t: { [any]: any }, readonly: boolean): ()

declare function clearteleportqueue(): ()
declare function getfflag(fflag: string): string
declare function getfflagtype(fflag: string): string
declare function getfpscap(): number
declare function gethwid(): string
declare function getobjects(asset: string): { Instance }
declare function httpget(url: string): string
declare function identifyexecutor(): (string, string)
declare function messagebox(text: string, caption: string, flags: number): number
declare function queueonteleport(code: string): ()
declare function request(options: HttpRequest): HttpResponse
declare function saveinstance(object: Instance?, options: { [any]: any }?): ()
declare function setclipboard(text: string): ()
declare function setfflag(fflag: string, value: any): ()
declare function setfpscap(cap: number): ()
declare function setrbxclipboard(text: string): ()

declare function getbspval(instance: Instance, property: string, base64: boolean): string
declare function gethiddenproperties(instance: Instance): { [string]: any }
declare function gethiddenproperty(instance: Instance, propertyname: string): (any, boolean)
declare function getpcd(trianglemeshpart: Instance): (string, string)
declare function getproperties(instance: Instance): { [string]: any }
declare function getproximitypromptduration(proximityprompt: ProximityPrompt): number
declare function getsimulationradius(): number
declare function isnetworkowner(instance: Instance): boolean
declare function isscriptable(instance: Instance, property: string): boolean
declare function sethiddenproperty(instance: Instance, property: string, value: any): boolean
declare function setproximitypromptduration(proximityprompt: ProximityPrompt, duration: number): ()
declare function setscriptable(instance: Instance, property: string, scriptable: boolean): ()
declare function setsimulationradius(simulationradius: number): ()

declare function decompile(target: Function | LuaSourceContainer | string): string
declare function dumpbytecode(target: Function): string
declare function getcallingscript(): BaseScript?
declare function getloadedmodules(): { ModuleScript }
declare function getrunningscripts(): { BaseScript }
declare function getscriptbytecode(script: BaseScript): string
declare function getscriptclosure(script: BaseScript): Function
declare function getscriptfromthread(thread: thread): BaseScript?
declare function getscripthash(script: BaseScript): string
declare function getscripts(): { BaseScript }
declare function getscriptthread(script: BaseScript): thread?
declare function getthreadidentity(): number
declare function setthreadidentity(identity: number): ()

declare function cansignalreplicate(signal: RBXScriptSignal): boolean
declare function firesignal(signal: RBXScriptSignal, ...: any): ()
declare function getconnection(signal: RBXScriptSignal, index: number): Connection
declare function getconnections(signal: RBXScriptSignal): { Connection }
declare function getsignalarguments(signal: RBXScriptSignal): { string }
declare function getsignalargumentsinfo(signal: RBXScriptSignal): { ArgumentInfo }
declare function getsignalwhitelist(): { SignalWhitelistInfo }
declare function replicatesignal(signal: RBXScriptSignal, ...: any): ()

declare function cloneref(instance: Instance): Instance
declare function compareinstances(a: Instance, b: Instance): boolean
