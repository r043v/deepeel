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

		// Saturn movies pin their boot state in SyncSettings.json (ExpansionCart, Port1/Port2,
		// Region, Language, InitialTime, UseRealTime).  Saturnus is a generic Nyma core now, so
		// leaving these empty boots the US BIOS with the host clock and a digital pad: no Saturn
		// TAS can follow that.  masks.bin carries the same start points (see
		// dp_bizhawk_write_saturn_masks).
		private static NymaCore.NymaSyncSettings _satSync;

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
						Discs = { new SatDisc(Environment.GetEnvironmentVariable("BIZHAWK_SAT_DISC")) }, Settings = new(),
						SyncSettings = _satSync ?? new NymaCore.NymaSyncSettings(),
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
			// "SAT1" header from dp_bizhawk_write_saturn_masks: the movie's boot state travels with its
			// inputs.  mode 1 is the 3D pad (6 bytes/frame: buttons, X, Y, L, R); mode 0 keeps the
			// libretro-like 2-byte digital pad.
			bool satHeader = system == "sat" && masks.Length >= 12 && masks[0] == 'S' && masks[1] == 'A' && masks[2] == 'T' && masks[3] == '1';
			int satMode = satHeader ? masks[4] : 0, satLang = satHeader ? masks[5] : 0;
			bool sat3d = satHeader && satMode == 1;
			bool satRtcValid = satHeader && (masks[6] & 1) != 0 && masks.Length >= 12;
			uint satRtc = satRtcValid ? BitConverter.ToUInt32(masks, 8) : 0;
			int masksOff = satHeader ? 12 : 0;
			bool satMask16 = satHeader ? satMode == 0 : system == "sat" && Environment.GetEnvironmentVariable("BIZHAWK_SAT_MASK16") == "1";
			int maskWidth = sat3d ? 6 : satMask16 ? 2 : 1;
			int padFrames = (masks.Length - masksOff) / maskWidth;
			int ReadMask(byte[] data, int frame)
			{
				int off = masksOff + frame * maskWidth;
				if (frame < 0 || off < 0 || off + maskWidth > data.Length) return 0;
				return sat3d || satMask16 ? data[off] | (data[off + 1] << 8) : data[off];
			}
			byte AxisByte(int frame, int i) { int off = masksOff + frame * maskWidth + i; return frame < 0 || off >= masks.Length ? (byte)128 : masks[off]; }
			// BIZHAWK_INPUT_DELAY=k: the movie starts k frames late (idle input), for a core whose boot is slower than the one that
			// recorded the movie; the published frame number stays the movie frame (f + 1 - k), so the tiles remain comparable
			int dl = int.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_INPUT_DELAY"), out var dlv) && dlv > 0 ? dlv : 0;
			int frames = (args.Length > 4 ? Math.Min(int.Parse(args[4]), padFrames) : padFrames) + dl;
			if (system == "sat")   // the movie's SyncSettings.json start points, as Saturnus 2.2.1 applied them
			{
				_satSync = new NymaCore.NymaSyncSettings();
				_satSync.MednafenValues["ss.smpc.autortc"] = "0";       // InitialTime + UseRealTime=false
				_satSync.MednafenValues["ss.region_autodetect"] = "1";
				_satSync.MednafenValues["ss.region_default"] = "na";    // SyncSettings Region 1
				_satSync.PortDevices[0] = sat3d ? "3dpad" : "gamepad";  // SyncSettings Port1 = 2
				_satSync.PortDevices[1] = "gamepad";                    // SyncSettings Port2 = 1
			}
			using var fe = new DummyFrontend((efp, config, coreComm) => (Make(args[0], rom, coreComm, efp), 0));
			var def = fe.Core.ControllerDefinition;
			if (system == "sat" && Environment.GetEnvironmentVariable("BIZHAWK_SAT_DEBUG") == "1")
			{
				Console.Error.WriteLine("sat buttons: " + string.Join(" | ", def.BoolButtons));
				Console.Error.WriteLine("sat axes: " + string.Join(" | ", def.Axes.Keys));
			}
			if (system == "sat" && satRtcValid)   // SyncSettings InitialTime / Language, as Saturnus 2.2.1 SetRtc did
			{
				try
				{
					if (fe.Core is ISaveRam sram)
					{
						var blob = sram.CloneSaveRam(false);
						int tail = blob.Length - (1 + 7 + 4);   // valid, RTC raw, SaveMem
						if (tail >= 0)
						{
							Func<int, byte> bcd = v => (byte)((v / 10) << 4 | v % 10);
							var dt = DateTimeOffset.FromUnixTimeSeconds(satRtc).UtcDateTime;
							blob[tail] = 1;
							blob[tail + 1] = bcd(19 + (dt.Year - 1900) / 100);
							blob[tail + 2] = bcd((dt.Year - 1900) % 100);
							blob[tail + 3] = (byte)(((int)dt.DayOfWeek << 4) | dt.Month);
							blob[tail + 4] = bcd(dt.Day);
							blob[tail + 5] = bcd(dt.Hour);
							blob[tail + 6] = bcd(dt.Minute);
							blob[tail + 7] = bcd(dt.Second);
							blob[tail + 11] = (byte)((blob[tail + 11] & 0xF0) | (satLang & 0x0F));
							sram.StoreSaveRam(blob);
							Console.Error.WriteLine("sat rtc: " + dt.ToString("yyyy-MM-dd HH:mm:ss") + " language " + satLang);
						}
					}
				}
				catch (Exception e) { Console.Error.WriteLine("sat rtc: " + e.Message); }
			}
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
			// 3D-pad movies: the kernel's DpSaturnPad button layout (Up, Down, Left, Right, X, Y, Z,
			// Start, A, B, C) drives the P1 D-Pad and face buttons; the stick and shoulders are axes
			// in Saturnus, not buttons.  The movie's pad is analog (mask header mode 1).
			string Sat3d(string n) => def.BoolButtons.FirstOrDefault(b => b == "P1 " + n);
			var names3d = new[] { "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right", "X", "Y", "Z", "Start", "A", "B", "C" }.Select(Sat3d).ToArray();
			string satAxH = def.Axes.Keys.FirstOrDefault(k => k == "P1 Analog Left / Right");
			string satAxV = def.Axes.Keys.FirstOrDefault(k => k == "P1 Analog Up / Down");
			string satAxL = def.Axes.Keys.FirstOrDefault(k => k == "P1 L");
			string satAxR = def.Axes.Keys.FirstOrDefault(k => k == "P1 R");
			string satModeAnalog = def.BoolButtons.FirstOrDefault(b => b.StartsWith("P1 Mode: Set Analog"));
			if (sat3d && Environment.GetEnvironmentVariable("BIZHAWK_SAT_DEBUG") == "1")
				Console.Error.WriteLine("sat 3d: " + string.Join(", ", names3d.Select((n, i) => i + "=" + (n ?? "-"))) + " axes " + satAxH + " / " + satAxV + " / " + satAxL + " / " + satAxR);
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
			// frames go to the generic reference-frame pipe (src/core/refpipe.h): `deepeel desync ingest` writes the DSY3, the .scr and the
			// Watch tile.  It is the supervisor that started this process and sets DEEPEEL_REF_PIPE.
			var pipePath = Environment.GetEnvironmentVariable("DEEPEEL_REF_PIPE");
			if (string.IsNullOrEmpty(pipePath)) { Console.Error.WriteLine("bizhawk_dsy: run it through `deepeel desync ingest PIPE OUT -- mono bizhawk_dsy.exe ...` (DEEPEEL_REF_PIPE unset)"); Environment.Exit(2); }
			using var pipe = new FileStream(pipePath, FileMode.Open, FileAccess.Write, FileShare.None, 1 << 16);
			pipe.Write(Encoding.ASCII.GetBytes("DRP1"), 0, 4);
			var captureBuffers = new Dictionary<string, byte[]>();
			var blockNames = new Dictionary<string, byte[]>();
			var body = new MemoryStream(1 << 20); var bw = new BinaryWriter(body); int blocksInRecord = 0;
			byte[] CaptureBuffer(string blk, long size)
			{
				if (!captureBuffers.TryGetValue(blk, out var buf) || buf == null || buf.LongLength != size)
					captureBuffers[blk] = buf = new byte[size];
				return buf;
			}
			void WriteBlk(string blk, byte[] buf)
			{
				if (!blockNames.TryGetValue(blk, out var bn)) blockNames.Add(blk, bn = Encoding.ASCII.GetBytes(blk));
				bw.Write((byte)bn.Length); bw.Write(bn); bw.Write((uint)buf.Length); bw.Write(buf); blocksInRecord++;
			}
			bool wantScreen = !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("DEEPEEL_SCREEN_OUT"));
			for (int f = 0; f < frames; f++)
			{
				curF = f + 1; if (addPad != null && curF == ptLo - 1) { addPad(); addPad = null; }
				int mask1 = ReadMask(masks, f - dl);
				int mask2 = masks2 == null ? 0 : ReadMask(masks2, f - dl);
				if (sat3d)
				{
					for (int i = 0; i < names3d.Length; i++)
						if (names3d[i] != null) controller[names3d[i]] = (mask1 & (1 << i)) != 0;
					// the old Saturnus wire bytes are 0..255; Saturnus 2.x axes are 0..65535 with 8000h neutral
					if (satAxH != null) controller.AcceptNewAxis(satAxH, AxisByte(f - dl, 2) * 257);
					if (satAxV != null) controller.AcceptNewAxis(satAxV, AxisByte(f - dl, 3) * 257);
					if (satAxL != null) controller.AcceptNewAxis(satAxL, AxisByte(f - dl, 4) * 257);
					if (satAxR != null) controller.AcceptNewAxis(satAxR, AxisByte(f - dl, 5) * 257);
					if (satModeAnalog != null) controller[satModeAnalog] = true;   // the TAS's 3D pad runs in analog mode
				}
				else
				{
					for (int i = 0; i < names.Length; i++)
					{
						if (names[i] != null) controller[names[i]] = (mask1 & (1 << i)) != 0;
						if (names2 != null && names2[i] != null) controller[names2[i]] = (mask2 & (1 << i)) != 0;
					}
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
				body.SetLength(0); blocksInRecord = 0;
				if (feed != null || wantScreen)   // the reserved "@screen" block: u16 width, u16 height, BGRA pixels (the reader writes the .scr and the Watch tile)
				{
					var vbs = vp.GetVideoBuffer(); int sw = vp.BufferWidth, sh = vp.BufferHeight;
					var shot = new byte[4 + sw * sh * 4];
					shot[0] = (byte)sw; shot[1] = (byte)(sw >> 8); shot[2] = (byte)sh; shot[3] = (byte)(sh >> 8);
					Buffer.BlockCopy(vbs, 0, shot, 4, sw * sh * 4);
					WriteBlk("@screen", shot);
				}
				if (feed != null)
				{
					if (Environment.GetEnvironmentVariable("BIZHAWK_VIDEO_LOG") != null && f % (int.TryParse(Environment.GetEnvironmentVariable("BIZHAWK_VIDEO_EVERY"), out var ve) && ve > 0 ? ve : 100) == 0) { var vb = vp.GetVideoBuffer(); int nz = 0; foreach (var p in vb) if ((p & 0xFFFFFF) != 0) nz++; Console.Error.WriteLine("video f=" + f + " " + vp.BufferWidth + "x" + vp.BufferHeight + " nonblack=" + nz + " pad=" + mask1.ToString("x2")); }
					worked += (DateTime.UtcNow - tf).TotalSeconds;
					var fb = new byte[16];   // the "@feed" block: frame shown, total, done on the movie's last frame, speed without the pacing sleeps (tenths of frames/s)
					BitConverter.GetBytes((uint)Math.Max(f + 1 - dl, 0)).CopyTo(fb, 0); BitConverter.GetBytes((uint)(frames - dl)).CopyTo(fb, 4);
					BitConverter.GetBytes(f + 1 == frames ? 1u : 0u).CopyTo(fb, 8); BitConverter.GetBytes((uint)((f + 1) / Math.Max(worked, 1e-3) * 10)).CopyTo(fb, 12);
					WriteBlk("@feed", fb);
					var due = syncFeed ? TimeSpan.Zero : t0.AddSeconds((f + 1) / (double)feedFps) - DateTime.UtcNow;
					if (due > TimeSpan.Zero) Thread.Sleep(due);
				}
				if (system == "ngp")
				{
					var buf = new byte[ngpLen];
					if (lo == 0 && hi >= ngpLen) ngpDom.BulkPeekByte(ngpBase.RangeToExclusive(ngpBase + ngpLen), buf);
					else for (long a = 0; a < ngpLen; a++) buf[a] = ngpDom.PeekByte(ngpBase + a);
					WriteBlk("wram", buf);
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
				bw.Flush();
				var rh = new byte[10];   // u32 frame, u32 size, u16 block count
				BitConverter.GetBytes((uint)(f + 1)).CopyTo(rh, 0); BitConverter.GetBytes((uint)(2 + body.Length)).CopyTo(rh, 4); BitConverter.GetBytes((ushort)blocksInRecord).CopyTo(rh, 8);
				pipe.Write(rh, 0, 10); pipe.Write(body.GetBuffer(), 0, (int)body.Length);
			}
			pipe.Flush();
			if (traceSink != null) traceSink.Close();
		}
	}
}
