// bizhawk_dsy: replay a movie (masks.bin) through any supported BizHawk core and write the per-frame state in the
// DSY1 exchange format (src/core/desync.h), so `deepeel desync` compares BizHawk with a deepeel core.
// The memory blocks are the core's own domains (RAM-like ones, never ROM / System Bus), so the same tool serves
// every system; a system is one line in Cores[].
//
// usage: bizhawk_dsy SYSTEM ROM masks.bin out.dsy [FRAMES]       SYSTEM: gen | sms | nes | pce
//   masks.bin: one byte per frame, the lr_dsy layout (bit0 Up 1 Down 2 Left 3 Right 4 B 5 A 6 Select 7 Start);
//   each bit drives the core button whose name ends with the same word (first controller port).
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Threading;
using System.Linq;
using System.Text;

using BizHawk.Common;
using BizHawk.Client.Common;
using BizHawk.Emulation.Common;
using BizHawk.Emulation.Cores;
using BizHawk.Emulation.Cores.Consoles.Sega.gpgx;
using BizHawk.Emulation.Cores.Consoles.NEC.PCE;
using BizHawk.Emulation.Cores.PCEngine;
using BizHawk.Emulation.Cores.Nintendo.NES;
using BizHawk.Emulation.Cores.Nintendo.Gameboy;
using BizHawk.Emulation.Cores.Nintendo.GBHawk;
using BizHawk.Emulation.Cores.Waterbox;
using BizHawk.Emulation.Cores.Consoles.SNK;
using SMSHawk = BizHawk.Emulation.Cores.Sega.MasterSystem.SMS;
using BizHawk.Tests.Testroms;
using BizHawk.Emulation.DiscSystem;
using BizHawk.Emulation.Cores.Consoles.Sega.Saturn;

namespace BizhawkDsy
{
	// Nyma cores read the asset's file name and extension (DummyRomAsset leaves RomPath unimplemented)
	internal sealed class PceRom : IRomAsset
	{
		public PceRom(byte[] d) { RomData = d; FileData = d; }
		public byte[] RomData { get; }
		public byte[] FileData { get; }
		public string Extension => ".pce";
		public string RomPath => "game.pce";
		public GameInfo Game => GameInfo.NullInstance;
	}

	internal sealed class PcSink : ITraceSink
{
	public int Frame; public Func<long> Clock;
	private readonly StreamWriter _w; private readonly int _first;
	public PcSink(string path, string first)
	{
		_w = new StreamWriter(path) { AutoFlush = false };
		_first = first != null ? int.Parse(first) : 1;
		_w.Write("frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n");
	}
	public void Put(TraceInfo info)
	{
		if (Frame < _first) return;
		var d = info.Disassembly; int n = 0;
		if (d.Length > 8 && d[2] == ':' && d[7] == ':' && Uri.IsHexDigit(d[0]) && Uri.IsHexDigit(d[3])) d = d.Substring(3);   // PCEHawk "MM:PPPP:" (MPR:PC): the logical PC, as deepeel logs it
		while (n < d.Length && Uri.IsHexDigit(d[n])) n++;
		if (n == 0 || n > 6) return;   // not an instruction line
		_w.Write(Frame + "\t0\tcpu\t" + (Clock != null ? Clock() : 0) + "\t0\t" + Convert.ToUInt32(d.Substring(0, n), 16).ToString("x6") + "\t0\t0\t0\t0\t0\t0\t0\t0\t0\t-\n");
	}
	// BIZHAWK_TRACE_WRITES=1: the bus writes too (unit write, pc column = address, a column = value), what `desync first --unit write` compares
	public void PutWrite(uint addr, ushort val)
	{
		if (Frame < _first) return;
		_w.Write(Frame + "\t0\twrite\t0\t0\t" + addr.ToString("x6") + "\t0\t" + val.ToString("x2") + "\t0\t0\t0\t0\t0\t0\t0\t-\n");
	}
	public void Close() { _w.Flush(); _w.Dispose(); }
}

internal sealed class SatDisc : IDiscAsset
	{
		public SatDisc(string path) { DiscData = Disc.LoadAutomagic(path); DiscType = DiscType.SegaSaturn; DiscName = Path.GetFileNameWithoutExtension(path); }
		public Disc DiscData { get; set; }
		public DiscType DiscType { get; set; }
		public string DiscName { get; set; }
	}

	internal static class Program
	{
		private static readonly string[] Words = { "Up", "Down", "Left", "Right", "B", "A", "Select", "Start" };

		// domain name -> DSY1 block name; anything not listed is not written (ROM, System Bus, CartRAM...)
		private static readonly Dictionary<string, string> Blocks = new()
		{
			{ "68K RAM", "wram" }, { "Main RAM", "wram" }, { "WRAM", "wram" }, { "RAM", "wram" },
			{ "Work Ram High", "wram" }, { "Work Ram Low", "lram" }, { "VDP2 Ram", "vram" }, { "VDP2 CRam", "cram" },   // Saturnus (Mednafen ss)
			{ "cdlog", "cdlog" }, { "irqlog", "irqlog" }, { "sh2", "sh2" }, { "sh2s", "sh2s" }, { "vdp2reg", "vdp2reg" }, { "scu", "scu" }, { "smpc", "smpc" }, { "scsp", "scsp" }, { "vdp1reg", "vdp1reg" }, { "sound", "sound" }, { "VDP1 Ram", "vdp1" },   // the exchange domains of the patched ss core (tools/bizhawk_ss_dsy.patch), same blocks as the Yabause and Ymir hooks
			{ "Z80 RAM", "zram" }, { "Main Memory", "wram" }, { "Work Ram", "wram" }, { "CIRAM (nametables)", "vram" }, { "PALRAM", "cram" }, { "OAM", "oam" }, { "VRAM", "vram" }, { "CRAM", "cram" }, { "VSRAM", "vsrm" },
		};

		private static IEmulator Make(string system, byte[] rom, CoreComm coreComm, DummyFrontend.EmbeddedFirmwareProvider efp)
		{
			switch (system)
			{
				case "gen":
					return new GPGX(new CoreLoadParameters<GPGX.GPGXSettings, GPGX.GPGXSyncSettings>
					{
						Comm = coreComm, DeterministicEmulationRequested = true, Game = GameInfo.NullInstance,
						Roms = { new DummyRomAsset(rom, VSystemID.Raw.GEN) }, Settings = new(), SyncSettings = new() { UseSixButton = Environment.GetEnvironmentVariable("BIZHAWK_GEN_SIX") == "1" },   // BIZHAWK_GEN_SIX=1 for a six-button pad (the BK2 SyncSettings.json says which)
					});
				case "sms":
					return new SMSHawk(coreComm, GameInfo.NullInstance, rom, new(), new SMSHawk.SmsSyncSettings { UseBios = false });
				case "nes":
					BizHawk.Emulation.Common.Database.InitializeDatabase(Environment.GetEnvironmentVariable("BIZHAWK_GAMEDB") ?? (Environment.GetEnvironmentVariable("HOME") + "/dev/BizHawk/Assets/gamedb"), null, true);   // NesHawk waits on the game database
					BootGodDb.Initialize(Environment.GetEnvironmentVariable("BIZHAWK_GAMEDB") ?? (Environment.GetEnvironmentVariable("HOME") + "/dev/BizHawk/Assets/gamedb"));   // NesHawk, the BizHawk NES core
					efp.EmbedPathMap[new FirmwareID("NES", "Bios_FDS")] = "none";   // no FDS BIOS: the provider answers "absent" instead of throwing
					return new NES(coreComm, GameInfo.NullInstance, rom, new(), new NES.NESSyncSettings   // work RAM at zero like deepeel's machines; BIZHAWK_NES_RAM=power keeps the core's FCEUX power-up pattern
					{ InitialWRamStatePattern = Environment.GetEnvironmentVariable("BIZHAWK_NES_RAM") == "power" ? new byte[0] : new byte[] { 0 } });
				case "gbbios":   // Gambatte booting the DMG BootROM (movies recorded with "Use official Nintendo BootROM"); BIZHAWK_GB_BIOS = the file
					{
						var bios = Environment.GetEnvironmentVariable("BIZHAWK_GB_BIOS") ?? (Environment.GetEnvironmentVariable("HOME") + "/dev/m0boy/roms/gb/[BIOS] Nintendo Game Boy Boot ROM (World) (Rev 1).gb");
						efp.UseReflectionCache(new[] { "gbbios" }, _ => File.OpenRead(bios));
						efp.EmbedPathMap[new FirmwareID("GB", "World")] = "gbbios";
					}
					return new Gameboy(coreComm, GameInfo.NullInstance, rom, new(), new Gameboy.GambatteSyncSettings { EnableBIOS = true, ConsoleMode = Gameboy.GambatteSyncSettings.ConsoleModeType.GB }, true);
				case "gb":    // Gambatte, the BizHawk Game Boy / Game Boy Color core (no BootROM: BizHawk's own power-on state)
				case "gbc":
					return new Gameboy(coreComm, GameInfo.NullInstance, rom, new(), new Gameboy.GambatteSyncSettings
					{ ConsoleMode = system == "gbc" ? Gameboy.GambatteSyncSettings.ConsoleModeType.GBC : Gameboy.GambatteSyncSettings.ConsoleModeType.GB }, true);
				case "gbhawk":   // GBHawk (BizHawk 2.0-2.3 era Game Boy core, boots the DMG BootROM); BIZHAWK_GB_BIOS = the boot ROM file
					{
						var bios = Environment.GetEnvironmentVariable("BIZHAWK_GB_BIOS") ?? (Environment.GetEnvironmentVariable("HOME") + "/dev/m0boy/roms/gb/[BIOS] Nintendo Game Boy Boot ROM (World) (Rev 1).gb");
						efp.UseReflectionCache(new[] { "gbbios" }, _ => File.OpenRead(bios));   // the provider only knows embedded resources: serve the file under one name
						efp.EmbedPathMap[new FirmwareID("GB", "World")] = "gbbios";
					}
					return new GBHawk(coreComm, GameInfo.NullInstance, rom, new(), new GBHawk.GBSyncSettings { ConsoleMode = GBHawk.GBSyncSettings.ConsoleModeType.GB });
				case "pce":   // TurboNyma (Mednafen PCE, waterbox), the BizHawk PC Engine core
					return new TurboNyma(new CoreLoadParameters<NymaCore.NymaSettings, NymaCore.NymaSyncSettings>
					{
						Comm = coreComm, DeterministicEmulationRequested = true, Game = GameInfo.NullInstance,
						Roms = { new PceRom(rom) }, Settings = new(), SyncSettings = new(),
					});
				case "pcehawk":   // PCEHawk (Vecna's C# core): the core BizHawk movies up to 2.4 were recorded on
					return new PCEngine(new CoreLoadParameters<PCEngine.PCESettings, PCEngine.PCESyncSettings>
					{
						Comm = coreComm, DeterministicEmulationRequested = true, Game = GameInfo.NullInstance,
						Roms = { new PceRom(rom) }, Settings = new(), SyncSettings = new(),
					});
				case "ngp":   // NeoPop (Mednafen, waterbox), the BizHawk NGP core; the movie's .ngc extension selects the Color BIOS path
					return new NeoGeoPort(coreComm, rom, GameInfo.NullInstance, new(), new(), deterministic: true, ".ngc");
				case "sat":   // Saturnus (Mednafen 1.32.1 ss, waterbox): the core BizHawk 2.x runs; ROM = the .cue/.mds/.ccd path; BIZHAWK_SAT_BIOS = BIOS file (one for J and U)
					{
						var bios = Environment.GetEnvironmentVariable("BIZHAWK_SAT_BIOS") ?? (Environment.GetEnvironmentVariable("HOME") + "/dev/m0boy/roms/saturn/Sega Saturn BIOS v1.00 (1994)(Sega)(JP)(M6).bin");
						efp.UseReflectionCache(new[] { "satbios" }, _ => File.OpenRead(bios));
						efp.EmbedPathMap[new FirmwareID("SAT", "J")] = "satbios";
						efp.EmbedPathMap[new FirmwareID("SAT", "U")] = "satbios";
					}
					return new Saturnus(new CoreLoadParameters<NymaCore.NymaSettings, NymaCore.NymaSyncSettings>
					{
						Comm = coreComm, DeterministicEmulationRequested = true, Game = GameInfo.NullInstance,
						Discs = { new SatDisc(Environment.GetEnvironmentVariable("BIZHAWK_SAT_DISC")) }, Settings = new(), SyncSettings = new(),
					});
				case "ws":   // Cygne (Mednafen WonderSwan, BizSwan native): the core TASVideos WonderSwan movies were recorded on
					return new BizHawk.Emulation.Cores.WonderSwan.WonderSwan(rom, true, new(), new());
				default:
					Console.Error.WriteLine("unknown system " + system + " (gen | sms | nes | gb | gbc | gbbios | gbhawk | pce | pcehawk | ngp | ws | sat)");
					Environment.Exit(2);
					return null;
			}
		}

		private static void Main(string[] args)
		{
			if (args.Length < 4) { Console.Error.WriteLine("usage: bizhawk_dsy SYSTEM ROM masks.bin out.dsy [FRAMES]"); Environment.Exit(2); }
			var system = args[0];
			var rom = args[0] == "sat" ? new byte[0] : File.ReadAllBytes(args[1]);   // sat: the disc is opened by path
			if (args[0] == "sat") Environment.SetEnvironmentVariable("BIZHAWK_SAT_DISC", args[1]);
			var masks = File.ReadAllBytes(args[2]);
			// Full Saturn pad masks use the libretro button bits emitted by saturn_bkm.py.
			bool satMask16 = system == "sat" && Environment.GetEnvironmentVariable("BIZHAWK_SAT_MASK16") == "1";
			int maskWidth = satMask16 ? 2 : 1;
			if (masks.Length % maskWidth != 0) throw new InvalidDataException("incomplete pad 1 mask");
			int ReadMask(byte[] data, int frame) => frame < 0 || frame >= data.Length / maskWidth ? 0
				: satMask16 ? data[2 * frame] | (data[2 * frame + 1] << 8) : data[frame];
			// BIZHAWK_INPUT_DELAY=k: the movie starts k frames late (idle input), for a core whose boot is slower than the one that
			// recorded the movie; the published frame number stays the movie frame (f + 1 - k), so the tiles remain comparable
			int dl = int.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_INPUT_DELAY"), out var dlv) && dlv > 0 ? dlv : 0;
			int frames = (args.Length > 4 ? Math.Min(int.Parse(args[4]), masks.Length / maskWidth) : masks.Length / maskWidth) + dl;
			using var fe = new DummyFrontend((efp, config, coreComm) => (Make(args[0], rom, coreComm, efp), 0));
			var def = fe.Core.ControllerDefinition;
			var pre = args[0] == "ngp" || args[0] == "gb" || args[0] == "gbc" || args[0] == "gbhawk" || args[0] == "gbbios" ? "" : "P1 ";   // NGP and Gambatte: no port prefix   // NGP: the NeoPop controller has no port prefix
			string[] satButtons = { "A", "X", null, "Start", "Up", "Down", "Left", "Right", "B", "Y", "Z", "C", "L", "R" };
			string[] NamesFor(string prefix)
			{
				if (satMask16)
					return satButtons.Select(button => button == null ? null : def.BoolButtons.FirstOrDefault(b => b == prefix + button)).ToArray();
				var nm = new string[8];
				for (int i = 0; i < 8; i++)   // PC Engine names: II = B, I = A, Run = Start; NGP: bit 6 = Option
					nm[i] = def.BoolButtons.FirstOrDefault(b => b.StartsWith(prefix) && ((prefix == "" && b == Words[i]) || b.EndsWith(" " + ((system == "gen" || system == "sat") && i == 6 ? "C" : system == "ngp" && i == 6 ? "Option" : Words[i])) || ((system == "pce" || system == "pcehawk") && b.EndsWith(" " + (i == 4 ? (system == "pcehawk" ? "B2" : "II") : i == 5 ? (system == "pcehawk" ? "B1" : "I") : i == 7 ? "Run" : "\0")))));
				return nm;
			}
			var names = args[0] == "ws"   // deepeel's pad bits -> Cygne buttons (Y1 up, Y3 down, X1 left, X3 right; no Select)
				? new[] { "P1 Y1", "P1 Y3", "P1 X1", "P1 X3", "P1 B", "P1 A", null, "P1 Start" } : NamesFor(pre);
			// BIZHAWK_MASKS_P2=<file>: the second controller (same layout), when the movie drives one (`deepeel desync masks` writes it as <masks>.p2)
			var p2File = Environment.GetEnvironmentVariable("BIZHAWK_MASKS_P2");
			var masks2 = p2File != null && args[0] != "ngp" ? File.ReadAllBytes(p2File) : null;
			if (masks2 != null && masks2.Length % maskWidth != 0) throw new InvalidDataException("incomplete pad 2 mask");
			var names2 = masks2 != null ? NamesFor("P2 ") : null;
			var labels = satMask16 ? satButtons : Words;
			if (names2 != null) Console.Error.WriteLine("pad 2: " + string.Join(", ", names2.Where(n => n != null)));
			Console.Error.WriteLine("buttons: " + string.Join(", ", names.Select((n, i) => (labels[i] ?? "-") + "=" + (n ?? "-"))));
			var controller = new SimpleController(def);
			var domains = fe.CoreAsMemDomains;
			if (system == "sat" && Environment.GetEnvironmentVariable("DEEPEEL_SAT_CDLOG_SECTOR_COUNT") != null)
			{
				var sectorCount = domains.FirstOrDefault(d => d.Name == "dp_cd_log_sector_count")
					?? throw new InvalidOperationException("Saturn core lacks the CD sector count logging hook");
				sectorCount.PokeByte(0, 1);
			}
			var watch = Environment.GetEnvironmentVariable("BIZHAWK_SAT_WATCH_WRITE");
			MemoryDomain watchTotal = null, watchRing = null;
			var watchCount = watch == null ? null : new byte[4];
			var writes = watch == null ? null : new byte[256 * 20];
			uint writesRead = 0;
			Action watchEnable = null;
			int watchFrom = 0;
			if (watch != null)
			{
				var fields = watch.Split(':');
				if (system != "sat" || fields.Length != 2)
					throw new ArgumentException("BIZHAWK_SAT_WATCH_WRITE requires Saturn and HEX_ADDRESS:HEX_LENGTH");
				uint address = Convert.ToUInt32(fields[0], 16), size = Convert.ToUInt32(fields[1], 16);
				if (size == 0 || (ulong)address + size > 0x08000000)
					throw new ArgumentOutOfRangeException(nameof(watch), "expected a physical Saturn bus range");
				MemoryDomain RequireWatchDomain(string name) => domains.FirstOrDefault(d => d.Name == name)
					?? throw new InvalidOperationException("Saturn core lacks the bus-write watch hooks: " + name);
				void ConfigureWatch(string name, uint value)
				{
					var d = RequireWatchDomain(name);
					for (int b = 0; b < 4; b++) d.PokeByte(b, (byte)(value >> (8 * b)));
				}
				watchTotal = RequireWatchDomain("dp_watch_total");
				watchRing = RequireWatchDomain("dp_watch_ring");
				ConfigureWatch("dp_watch_address", address);
				var from = Environment.GetEnvironmentVariable("BIZHAWK_SAT_WATCH_FROM");
				if (from != null && (!int.TryParse(from, out watchFrom) || watchFrom < 0))
					throw new ArgumentException("BIZHAWK_SAT_WATCH_FROM requires a nonnegative frame number");
				watchEnable = () => ConfigureWatch("dp_watch_length", size);
			}
			var picked = new List<(string block, MemoryDomain dom)>();
			var used = new HashSet<string>();
			foreach (var d in domains)
				if (Blocks.TryGetValue(d.Name, out var blk) && used.Add(blk)) picked.Add((blk, d));
			// NGP: deepeel declares its work RAM as the 12 KiB at $4000; NeoPop's 16 KiB "RAM" domain is that CPU window
			// ($4000-$7FFF), so the game's WRAM starts at domain offset 0 (BIZHAWK_NGP_WRAM_BASE/LEN to override)
			MemoryDomain ngpDom = null;
			long ngpBase = 0x0000, ngpLen = 0x3000;
			if (system == "ngp")
			{
				if (long.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_NGP_WRAM_BASE"), out var b2)) ngpBase = b2;
				if (long.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_NGP_WRAM_LEN"), out var l2)) ngpLen = l2;
				ngpDom = domains.FirstOrDefault(d => (d.Name.Contains("RAM") || d.Name.Contains("ram")) && d.Size >= ngpBase + ngpLen && d.Name == "RAM");
				if (ngpDom == null) { Console.Error.WriteLine("ngp: no RAM domain covering $" + ngpBase.ToString("x") + "+$" + ngpLen.ToString("x") + "; domains: " + string.Join(", ", domains.Select(d => d.Name + "(" + d.Size + ")"))); Environment.Exit(2); }
				Console.Error.WriteLine("ngp: wram $" + ngpBase.ToString("x") + "+$" + ngpLen.ToString("x") + " from domain '" + ngpDom.Name + "' (" + ngpDom.Size + ")");
			}
			Console.Error.WriteLine("domains: " + string.Join(", ", domains.Select(d => d.Name + "(" + d.Size + ")")));
			Console.Error.WriteLine("blocks: " + string.Join(", ", picked.Select(p => p.block + "<-" + p.dom.Name + "(" + p.dom.Size + ")")));
			// BIZHAWK_DSY_RANGE=lo-hi (hex, inclusive): only that window of every block is read, the rest stays zero
			long lo = 0, hi = long.MaxValue;
			var rg = Environment.GetEnvironmentVariable("BIZHAWK_DSY_RANGE");
			if (rg != null) { var p = rg.Split('-'); lo = Convert.ToInt64(p[0], 16); hi = Convert.ToInt64(p[1], 16) + 1; }
			// BIZHAWK_FEED=<file>: also publish each frame to the watch window's reference tile (src/explore/md_ref_feed.h
			// layout, the file must exist with the 'MDRF' magic: tools/watch_bizhawk.sh creates it); BIZHAWK_FEED_FPS paces it (default 60)
			MemoryMappedViewAccessor feed = null; var vp = fe.Core.AsVideoProvider();
			var feedPath = Environment.GetEnvironmentVariable("BIZHAWK_FEED");
			if (feedPath != null) feed = MemoryMappedFile.CreateFromFile(feedPath, FileMode.Open, null, 36 + 426 * 262 * 4).CreateViewAccessor();
			int feedFps = int.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_FEED_FPS"), out var ff) ? ff : 60;
			var t0 = DateTime.UtcNow; double worked = 0; bool syncFeed = Environment.GetEnvironmentVariable("BIZHAWK_FEED_SYNC") == "1";
			// BIZHAWK_PADTRACE=lo-hi (frames): PCEHawk only, prints every pad port read (frame, VDC line, CPU cycles) to stderr
			var pt = Environment.GetEnvironmentVariable("BIZHAWK_PADTRACE"); int ptLo = 0, ptHi = -1, curF = 0; Action addPad = null;
			if (pt != null && fe.Core is PCEngine pcc)
			{
				var q = pt.Split('-'); ptLo = int.Parse(q[0]); ptHi = int.Parse(q[1]);
				var vdcF = typeof(PCEngine).GetField("VDC1"); var scF = typeof(VDC).GetField("ScanLine");
				addPad = () => pcc.MemoryCallbacks.Add(new MemoryCallback("System Bus", MemoryCallbackType.Read, "pad", (a, v, fl) =>
				{
					if (a == 0x1000 && curF >= ptLo && curF <= ptHi) Console.Error.WriteLine("PADREAD f=" + curF + " ln=" + scF.GetValue(vdcF.GetValue(pcc)) + " cyc=" + pcc.TotalExecutedCycles + " v=" + v.ToString("x2"));
				return null;
			}, null, null));
				var prevAdd = addPad;
				addPad = () => { prevAdd(); pcc.MemoryCallbacks.Add(new MemoryCallback("System Bus", MemoryCallbackType.Write, "vdcw", (a, v, fl) =>
				{
					if (a < 4 && curF >= ptLo && curF <= ptHi) Console.Error.WriteLine("VDCW f=" + curF + " ln=" + scF.GetValue(vdcF.GetValue(pcc)) + " a=" + a + " v=" + v.ToString("x2") + " cyc=" + pcc.TotalExecutedCycles);
					return null;
				}, null, null)); };
			}
			// BIZHAWK_TRACE=<file>: the core's CPU instruction trace as a timing TSV (`deepeel desync first --unit cpu` reads it): one row per
			// executed instruction, frame = the movie frame being run, pc from the head of the core's own disassembly line
			var tracePath = Environment.GetEnvironmentVariable("BIZHAWK_TRACE");
			PcSink traceSink = null;
			if (tracePath != null)
			{
				var tr = fe.Core.ServiceProvider.GetService<ITraceable>();
				if (tr == null) { Console.Error.WriteLine("this core has no CPU trace (ITraceable)"); Environment.Exit(3); }
				traceSink = new PcSink(tracePath, Environment.GetEnvironmentVariable("DEEPEEL_DSY_FROM"));
				tr.Sink = traceSink;
				if (fe.Core is PCEngine pcT) traceSink.Clock = () => pcT.TotalExecutedCycles;   // CPU cycles at the instruction (PCEHawk)
				if (Environment.GetEnvironmentVariable("BIZHAWK_TRACE_WRITES") == "1")
				{
					var dbg = fe.Core.ServiceProvider.GetService<IDebuggable>();
					if (dbg == null) { Console.Error.WriteLine("this core has no memory callbacks (IDebuggable)"); Environment.Exit(3); }
					var sinkW = traceSink;
					// the widest bus scope the core offers ("System Bus", else the first with BUS in its name, else the first)
					var avail = dbg.MemoryCallbacks.AvailableScopes; string scope = avail.Contains("System Bus") ? "System Bus" : avail.FirstOrDefault(x => x.ToUpperInvariant().Contains("BUS")) ?? avail.First();
					dbg.MemoryCallbacks.Add(new MemoryCallback(scope, MemoryCallbackType.Write, "dsyw", (a, v, fl) => { sinkW.PutWrite(a, (ushort)v); return null; }, null, null));
				}
			}
			using var w = new BinaryWriter(File.Create(args[3]));
			// DEEPEEL_DSY_SNAP=N (default 30): DSY3, a full block every N records and changed byte runs in between; 1 = plain DSY1
			uint snapN = uint.TryParse(Environment.GetEnvironmentVariable("DEEPEEL_DSY_SNAP"), out var sn) ? sn : 30u;
			if (system == "ngp") snapN = 1;
			var prevBlk = new Dictionary<string, byte[]>(); uint since = 0;
			var captureBuffers = new Dictionary<string, byte[]>();
			var blockNames = new Dictionary<string, byte[]>();
			var runs = new List<(int s, int e)>();
			if (snapN > 1) { w.Write(Encoding.ASCII.GetBytes("DSY3")); w.Write((byte)0); w.Write(snapN); }
			else w.Write(Encoding.ASCII.GetBytes("DSY1"));
			byte[] CaptureBuffer(string blk, long size)
			{
				if (!captureBuffers.TryGetValue(blk, out var buf) || buf == null || buf.LongLength != size)
					captureBuffers[blk] = buf = new byte[size];
				return buf;
			}
			void WriteBlk(string blk, byte[] buf)
			{
				if (!blockNames.TryGetValue(blk, out var bn)) blockNames.Add(blk, bn = Encoding.ASCII.GetBytes(blk));
				w.Write((byte)bn.Length); w.Write(bn);
				if (snapN <= 1) { w.Write((uint)buf.Length); w.Write(buf); return; }
				prevBlk.TryGetValue(blk, out var old);
				bool diff = since % snapN != 0 && old != null && old.Length == buf.Length;
				w.Write((byte)(diff ? 1 : 0)); w.Write((uint)buf.Length);
				if (!diff) w.Write(buf);
				else if (buf.AsSpan().SequenceEqual(old)) w.Write(0u);
				else
				{
					runs.Clear();
					int len = buf.Length, i = 0;
					while (i < len && buf[i] == old[i]) i++;
					while (i < len)
					{
						int e = i + 1;
						for (;;) { int nd = e; while (nd < len && buf[nd] == old[nd]) nd++; if (nd >= len || nd - e >= 16) break; e = nd + 1; }
						runs.Add((i, e)); i = e; while (i < len && buf[i] == old[i]) i++;
					}
					w.Write((uint)runs.Count);
					foreach (var (rs, re) in runs) { w.Write((uint)rs); w.Write((uint)(re - rs)); w.Write(buf, rs, re - rs); }
				}
				prevBlk[blk] = buf;
				captureBuffers[blk] = old;
			}
			var scrPath = Environment.GetEnvironmentVariable("DEEPEEL_SCREEN_OUT"); BinaryWriter scrOut = null;
			int scrEvery = int.TryParse(Environment.GetEnvironmentVariable("DEEPEEL_SCREEN_EVERY"), out var se) && se > 0 ? se : 1;
			if (!string.IsNullOrEmpty(scrPath)) { scrOut = new BinaryWriter(File.Create(scrPath)); scrOut.Write(Encoding.ASCII.GetBytes("DSC1")); }
			for (int f = 0; f < frames; f++)
			{
				curF = f + 1; if (addPad != null && curF == ptLo - 1) { addPad(); addPad = null; }
				int mask1 = ReadMask(masks, f - dl);
				int mask2 = masks2 == null ? 0 : ReadMask(masks2, f - dl);
				for (int i = 0; i < names.Length; i++)
				{
					if (names[i] != null) controller[names[i]] = (mask1 & (1 << i)) != 0;
					if (names2 != null && names2[i] != null) controller[names2[i]] = (mask2 & (1 << i)) != 0;
				}
				if (feed != null && syncFeed) while (f + 1 > dl && feed.ReadUInt32(28) + 2 < (uint)(f + 1 - dl)) Thread.Yield();   // two frames of slack: the lockstep ping-pong with 1 ms sleeps capped the pair near 7 frames/s   // replay sync: frame f+1 only once deepeel has published it
				var tf = DateTime.UtcNow;
				if (traceSink != null) traceSink.Frame = f + 1 - dl;
				if (f == watchFrom) watchEnable?.Invoke();
				fe.Core.FrameAdvance(controller, true, false);
				if (watchTotal != null && f >= watchFrom)
				{
					watchTotal.BulkPeekByte(0L.RangeToExclusive(4), watchCount);
					uint total = BitConverter.ToUInt32(watchCount, 0);
					if (total != writesRead)
					{
						if (total - writesRead > 256)
							throw new InvalidOperationException($"Saturn write watch overflow at frame {f + 1}; narrow the range");
						watchRing.BulkPeekByte(0L.RangeToExclusive(writes.Length), writes);
						for (; writesRead != total; writesRead++)
						{
							int off = (int)(writesRead & 255) * 20;
							uint info = BitConverter.ToUInt32(writes, off + 12);
							Console.Error.WriteLine($"wwatch frame={f} cpu={(info >> 8) & 1} dma={info >> 16} pipeline_pc={BitConverter.ToUInt32(writes, off + 8):x8} W{info & 255} {BitConverter.ToUInt32(writes, off):x8} <- {BitConverter.ToUInt32(writes, off + 4):x8} bus_clock={BitConverter.ToUInt32(writes, off + 16)}");
						}
					}
				}
				// BIZHAWK_PPM_DIR=<dir>: write the frame as <dir>/f000001.ppm (binary P6, native resolution), for pixel comparison with deepeel's --save-frames
				var ppmDir = Environment.GetEnvironmentVariable("BIZHAWK_PPM_DIR");
				if (ppmDir != null && f + 1 - dl >= 0)
				{
					var vb2 = vp.GetVideoBuffer(); int bw2 = vp.BufferWidth, bh2 = vp.BufferHeight;
					var ms2 = new MemoryStream(); var tw = new StreamWriter(ms2) { AutoFlush = false };
					tw.Write("P6\n" + bw2 + " " + bh2 + "\n255\n"); tw.Flush();
					foreach (var p in vb2) { ms2.WriteByte((byte)((p >> 16) & 0xFF)); ms2.WriteByte((byte)((p >> 8) & 0xFF)); ms2.WriteByte((byte)(p & 0xFF)); }
					File.WriteAllBytes(System.IO.Path.Combine(ppmDir, "f" + (f + 1).ToString("D6") + ".ppm"), ms2.ToArray());
				}
				// DEEPEEL_SCREEN_OUT=<file> (DEEPEEL_SCREEN_EVERY=n): the frame's screen as a DSC1 record (src/core/screencmp.h), compared by `desync run`
				if (scrOut != null && (f + 1) % scrEvery == 0)
				{
					var vbs = vp.GetVideoBuffer(); int sw = vp.BufferWidth, sh = vp.BufferHeight;
					scrOut.Write((uint)(f + 1)); scrOut.Write((ushort)sw); scrOut.Write((ushort)sh);
					for (int i = 0; i < sw * sh; i++) { int q = vbs[i]; scrOut.Write((ushort)((((q >> 19) & 31) << 11) | (((q >> 10) & 63) << 5) | ((q >> 3) & 31))); }
					scrOut.Flush();
				}
				if (feed != null)
				{
					int bw = vp.BufferWidth, bh = vp.BufferHeight, sx = (bw + 425) / 426, sy = (bh + 261) / 262, ow = bw / sx, oh = bh / sy;
					var vb = vp.GetVideoBuffer();
					if (Environment.GetEnvironmentVariable("BIZHAWK_VIDEO_LOG") != null && f % (int.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_VIDEO_EVERY"), out var ve) && ve > 0 ? ve : 100) == 0) { int nz = 0; foreach (var p in vb) if ((p & 0xFFFFFF) != 0) nz++; Console.Error.WriteLine("video f=" + f + " " + bw + "x" + bh + " nonblack=" + nz + " pad=" + mask1.ToString("x2")); }
					uint seq = feed.ReadUInt32(4);
					feed.Write(4, seq + 1);
					for (int y = 0; y < oh; y++) for (int x = 0; x < ow; x++) feed.Write(36 + (y * ow + x) * 4, (uint)vb[y * sy * bw + x * sx] | 0xFF000000u);
					feed.Write(8, (uint)Math.Max(f + 1 - dl, 0)); feed.Write(12, (uint)(frames - dl)); feed.Write(16, (uint)ow); feed.Write(20, (uint)oh); feed.Write(24, f + 1 == frames ? 1u : 0u);   // done=1 on the movie's last frame
					feed.Write(4, seq + 2);
					worked += (DateTime.UtcNow - tf).TotalSeconds;
					feed.Write(32, (uint)((f + 1) / Math.Max(worked, 1e-3) * 10));   // speed without the pacing sleeps, tenths of frames/s
					var due = syncFeed ? TimeSpan.Zero : t0.AddSeconds((f + 1) / (double)feedFps) - DateTime.UtcNow;
					if (due > TimeSpan.Zero) Thread.Sleep(due);
				}
				w.Write((uint)(f + 1)); w.Write((ushort)(system == "ngp" ? 1 : picked.Count + (system == "sat" ? 1 : 0)));
				if (system == "ngp")
				{
					var buf = new byte[ngpLen];
					if (lo == 0 && hi >= ngpLen) ngpDom.BulkPeekByte(ngpBase.RangeToExclusive(ngpBase + ngpLen), buf);
					else for (long a = 0; a < ngpLen; a++) buf[a] = ngpDom.PeekByte(ngpBase + a);
					var bn = Encoding.ASCII.GetBytes("wram");
					w.Write((byte)bn.Length); w.Write(bn); w.Write((uint)ngpLen); w.Write(buf);
				}
				else
				{
					foreach (var (blk, dom) in picked)
					{
						var buf = CaptureBuffer(blk, dom.Size);
						if (lo == 0 && hi >= dom.Size) dom.BulkPeekByte(0L.RangeToExclusive(dom.Size), buf);
						else for (long a = lo; a < Math.Min(hi, dom.Size); a++) buf[a] = dom.PeekByte(a);   // peeks are slow on a waterbox core: a window keeps replays fast
						WriteBlk(blk, buf);
					}
					if (system == "sat")   // "image": the picture cropped to 320x224, RGB888 (the native runtime's block)
					{
						var vbi = vp.GetVideoBuffer(); int iw = vp.BufferWidth, ih = vp.BufferHeight;
						var img = CaptureBuffer("image", 320 * 224 * 3);
						if (iw < 320 || ih < 224) Array.Clear(img, 0, img.Length);
						for (int y = 0; y < 224 && y < ih; y++) for (int x = 0; x < 320 && x < iw; x++) { int p = vbi[y * iw + x]; int o = (y * 320 + x) * 3; img[o] = (byte)(p >> 16); img[o + 1] = (byte)(p >> 8); img[o + 2] = (byte)p; }
						WriteBlk("image", img);
					}
				}
				since++;
			}
			if (traceSink != null) traceSink.Close();
		}
	}
}
