// Blackfern launcher: one file that fetches and unpacks the project, finds Unreal Engine 5.9, compiles the code,
// lets Unreal build the map once, and opens the game at its main menu. Later runs go straight to the game.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <winhttp.h>
#include <zlib.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
typedef std::wstring W; typedef std::string S; typedef uint64_t u64; typedef uint32_t u32;

static const wchar_t* AppName = L"Blackfern";
static const wchar_t* DataUrl = L"https://raw.githubusercontent.com/idkiforgatit/blackfern/main/data/";
static const int WantMajor = 5, WantMinor = 9;

// ---------------------------------------------------------------- small helpers
static W Wide(const S& s) { if (s.empty()) return W(); int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0); W r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], n); return r; }
static S Utf8(const W& s) { if (s.empty()) return S(); int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0, 0, 0); S r(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], n, 0, 0); return r; }
static W Env(const wchar_t* n) { wchar_t b[4096]; DWORD k = GetEnvironmentVariableW(n, b, 4096); return k && k < 4096 ? W(b, k) : W(); }
static bool IsFile(const W& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool IsDir(const W& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void MakeDirs(const W& p) { for (size_t i = 3; i <= p.size(); i++) if (i == p.size() || p[i] == L'\\') CreateDirectoryW(p.substr(0, i).c_str(), 0); }
static W Parent(const W& p) { size_t i = p.find_last_of(L'\\'); return i == W::npos ? W() : p.substr(0, i); }
static S ReadAll(const W& p, size_t most = 64u << 20)
{
	HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return S();
	LARGE_INTEGER z; GetFileSizeEx(h, &z); size_t n = (size_t)std::min<u64>(z.QuadPart, most); if ((u64)z.QuadPart > n) { LARGE_INTEGER o; o.QuadPart = z.QuadPart - n; SetFilePointerEx(h, o, 0, FILE_BEGIN); }
	S s(n, 0); DWORD g = 0; if (n) ReadFile(h, &s[0], (DWORD)n, &g, 0); s.resize(g); CloseHandle(h); return s;
}
static bool WriteAll(const W& p, const S& s)
{
	MakeDirs(Parent(p)); HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
	DWORD g = 0; bool ok = s.empty() || (WriteFile(h, s.data(), (DWORD)s.size(), &g, 0) && g == s.size()); CloseHandle(h); return ok;
}
static std::vector<S> Lines(const S& s) { std::vector<S> v; size_t a = 0; while (a < s.size()) { size_t b = s.find('\n', a); if (b == S::npos) b = s.size(); S l = s.substr(a, b - a); while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); v.push_back(l); a = b + 1; } return v; }
static bool Has(const S& s, const char* k) { return s.find(k) != S::npos; }

// ---------------------------------------------------------------- state shared by the window and the worker
enum { StepUnpack, StepEngine, StepCompile, StepMap, StepOpen, Steps };
static const wchar_t* StepName[Steps] = { L"Get the game files", L"Find Unreal Engine 5.9", L"Compile the code", L"Build the forest map", L"Open the main menu" };
enum Act { ActNone, ActEngine, ActStudio, ActRetry };
struct Problem { W Title, Body; S Details; Act What = ActNone; W OtherEngine, OtherVersion; };
static CRITICAL_SECTION Lock; static HWND Wnd; static UINT Dpi = 96;
static int Current = 0; static bool Failed = false, Finished = false, Asking = false; static W Status, StepNote[Steps]; static double Part = -1; static Problem Trouble; static ULONGLONG StepStart = 0;
static HANDLE Job = 0, Thread = 0; static volatile bool Stop = false; static W Root, Engine, ChosenEngine; static bool SkipStudio = false; static S Notes;
enum { MsgUpdate = WM_APP + 1, MsgDone, IdMain = 100, IdSecond, IdLogs };
struct Guard { Guard() { EnterCriticalSection(&Lock); } ~Guard() { LeaveCriticalSection(&Lock); } };
static void Tell(const W& s, double part = -1) { { Guard g; Status = s; Part = part; } PostMessageW(Wnd, MsgUpdate, 0, 0); }
static void Note(int step, const W& s) { { Guard g; StepNote[step] = s; } PostMessageW(Wnd, MsgUpdate, 0, 0); }
static void Begin(int step) { { Guard g; Current = step; Part = -1; StepStart = GetTickCount64(); } PostMessageW(Wnd, MsgUpdate, 0, 0); }
static bool Fail(const W& title, const W& body, const S& details = S(), Act what = ActRetry, const W& other = W(), const W& version = W())
{
	Problem p; p.Title = title; p.Body = body; p.Details = details; p.What = what; p.OtherEngine = other; p.OtherVersion = version; { Guard g; Trouble = p; Failed = true; } return false;
}
static W LogDir() { return Root + L"\\Saved\\LauncherLogs"; }
static W StateFile() { return Root + L"\\Saved\\launcher.txt"; }
static S GetState(const char* key) { for (auto& l : Lines(ReadAll(StateFile()))) if (l.compare(0, strlen(key), key) == 0 && l.size() > strlen(key) && l[strlen(key)] == '=') return l.substr(strlen(key) + 1); return S(); }
static void SetState(const char* key, const S& v) { S o; for (auto& l : Lines(ReadAll(StateFile()))) if (l.compare(0, strlen(key) + 1, S(key) + "=") != 0 && !l.empty()) o += l + "\r\n"; WriteAll(StateFile(), o + key + "=" + v + "\r\n"); }

// ---------------------------------------------------------------- running other programs
struct Run { DWORD Code = ~0u; bool Started = false; S Out; };
static std::vector<wchar_t> EnvBlock(const wchar_t* mode)
{
	std::vector<wchar_t> b; wchar_t* e = GetEnvironmentStringsW(); for (wchar_t* p = e; *p; p += wcslen(p) + 1) if (_wcsnicmp(p, L"BLACKFERN_LAUNCHER=", 19) != 0) b.insert(b.end(), p, p + wcslen(p) + 1);
	FreeEnvironmentStringsW(e); W v = W(L"BLACKFERN_LAUNCHER=") + mode; b.insert(b.end(), v.c_str(), v.c_str() + v.size() + 1); b.push_back(0); return b;
}
template <class F> static Run Execute(W cmd, const W& dir, const W& log, F onLine, bool hidden, const wchar_t* mode, void (*tick)() = 0)
{
	Run r; HANDLE rd = 0, wr = 0, lf = INVALID_HANDLE_VALUE; STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
	if (hidden)
	{
		SECURITY_ATTRIBUTES sa = { sizeof(sa), 0, TRUE }; CreatePipe(&rd, &wr, &sa, 0); SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
		si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = wr; si.hStdInput = 0;
	}
	if (!log.empty()) { MakeDirs(Parent(log)); lf = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0); }
	auto env = EnvBlock(mode); std::vector<wchar_t> c(cmd.begin(), cmd.end()); c.push_back(0);
	HANDLE job = CreateJobObjectW(0, 0);
	r.Started = CreateProcessW(0, c.data(), 0, 0, hidden, CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | (hidden ? CREATE_NO_WINDOW : 0), env.data(), dir.c_str(), &si, &pi);
	if (wr) CloseHandle(wr);
	if (r.Started)
	{
		AssignProcessToJobObject(job, pi.hProcess); { Guard g; Job = job; } ResumeThread(pi.hThread); S part; ULONGLONG last = 0;
		for (;;)
		{
			DWORD have = 0; bool idle = true;
			if (rd && PeekNamedPipe(rd, 0, 0, 0, &have, 0) && have)
			{
				char b[8192]; DWORD g = 0; if (ReadFile(rd, b, sizeof(b), &g, 0) && g)
				{
					idle = false; DWORD w; if (lf != INVALID_HANDLE_VALUE) WriteFile(lf, b, g, &w, 0); r.Out.append(b, g); part.append(b, g);
					for (size_t n; (n = part.find('\n')) != S::npos;) { S l = part.substr(0, n); part.erase(0, n + 1); while (!l.empty() && l.back() == '\r') l.pop_back(); onLine(l); }
				}
			}
			if (GetTickCount64() - last > 500) { last = GetTickCount64(); if (tick) tick(); PostMessageW(Wnd, MsgUpdate, 0, 0); }
			// The program itself decides when it is over: helpers it leaves running may keep the pipe open.
			if (idle && WaitForSingleObject(pi.hProcess, 60) == WAIT_OBJECT_0) { DWORD more = 0; if (!rd || !PeekNamedPipe(rd, 0, 0, 0, &more, 0) || !more) break; }
			if (Stop) { TerminateJobObject(job, 1); break; }
		}
		if (!part.empty()) onLine(part);
		GetExitCodeProcess(pi.hProcess, &r.Code); { Guard g; Job = 0; } CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
	}
	CloseHandle(job); if (rd) CloseHandle(rd); if (lf != INVALID_HANDLE_VALUE) CloseHandle(lf); return r;
}

// ---------------------------------------------------------------- 1. unpack
#pragma pack(push, 1)
struct Footer { char Magic[8]; u64 Index; u32 Count; u32 Id; u64 Raw; };
#pragma pack(pop)
struct Entry { W Path; u64 At, Packed, Raw; u32 Crc; int Method, Part; }; // Part 0 is this .exe, the others are data files
struct DataFile { W Name; u64 Size = 0; W Path; bool Fetched = false; HANDLE File = INVALID_HANDLE_VALUE; };
static u64 SizeOf(const W& p) { WIN32_FILE_ATTRIBUTE_DATA d; return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) ? (u64)d.nFileSizeHigh << 32 | d.nFileSizeLow : 0; }
static bool Fetch(const W& url, const W& to, u64 size, u64 before, u64 total)
{
	wchar_t host[256], path[2048]; URL_COMPONENTS u = { sizeof(u) }; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 2048; if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u)) return false;
	HINTERNET s = WinHttpOpen(AppName, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0); if (!s) s = WinHttpOpen(AppName, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
	HINTERNET c = s ? WinHttpConnect(s, host, u.nPort, 0) : 0, q = c ? WinHttpOpenRequest(c, L"GET", path, 0, 0, 0, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : 0; DWORD code = 0, n = sizeof(code), g; u64 got = 0; W tmp = to + L".part";
	bool ok = q && WinHttpSendRequest(q, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(q, 0) && WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &code, &n, 0) && code == 200;
	if (ok)
	{
		HANDLE o = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); std::vector<char> b(1 << 18); ok = o != INVALID_HANDLE_VALUE;
		while (ok && !Stop && WinHttpReadData(q, b.data(), (DWORD)b.size(), &n) && n) { ok = WriteFile(o, b.data(), n, &g, 0) && g == n; got += n; wchar_t t[96]; swprintf(t, 96, L"Downloading the game files: %d of %d MB", (int)((before + got) / 1000000), (int)(total / 1000000)); Tell(t, total ? (double)(before + got) / total : 0); }
		if (o != INVALID_HANDLE_VALUE) CloseHandle(o);
		ok = ok && !Stop && got == size && MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
	}
	if (q) WinHttpCloseHandle(q);
	if (c) WinHttpCloseHandle(c);
	if (s) WinHttpCloseHandle(s);
	return ok;
}
// Data files lie next to this .exe when the whole ZIP was downloaded. Otherwise they are fetched, and finished ones are kept for a retry.
static bool GetData(std::vector<DataFile>& data, const std::vector<bool>& need, const W& self)
{
	W store = Root + L"\\Saved\\Download", from = Env(L"BLACKFERN_DATA_URL"); if (from.empty()) from = DataUrl; u64 total = 0, before = 0;
	for (size_t i = 1; i < data.size(); i++) if (need[i]) { for (const W& d : { Parent(self) + L"\\data", store }) if (data[i].Path.empty() && SizeOf(d + L"\\" + data[i].Name) == data[i].Size) data[i].Path = d + L"\\" + data[i].Name; data[i].Fetched = data[i].Path.empty() || Parent(data[i].Path) == store; if (data[i].Path.empty()) total += data[i].Size; }
	for (size_t i = 1; i < data.size(); i++) if (need[i])
	{
		if (data[i].Path.empty())
		{
			MakeDirs(store); W to = store + L"\\" + data[i].Name; bool ok = false; Tell(L"Downloading the game files", total ? (double)before / total : 0);
			for (int t = 0; t < 3 && !ok && !Stop; t++) { if (t) Sleep(1500 * t); ok = Fetch(from + data[i].Name, to, data[i].Size, before, total); }
			if (Stop) return false;
			if (!ok) return Fail(L"The game files could not be downloaded", L"Check the internet connection and try again: finished files are kept. Or download everything at once: on github.com/idkiforgatit/blackfern choose Code, Download ZIP, extract the whole ZIP, and run Blackfern.exe from the extracted folder.");
			data[i].Path = to; before += data[i].Size;
		}
		data[i].File = CreateFileW(data[i].Path.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (data[i].File == INVALID_HANDLE_VALUE) return Fail(L"Could not read the game files", data[i].Path + L" cannot be opened. Try again.");
	}
	return true;
}
static bool ReadAt(HANDLE h, u64 at, void* p, DWORD n) { LARGE_INTEGER o; o.QuadPart = at; DWORD g = 0; return SetFilePointerEx(h, o, 0, FILE_BEGIN) && ReadFile(h, p, n, &g, 0) && g == n; }
static bool FileMatches(const W& p, const Entry& e)
{
	HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0); if (h == INVALID_HANDLE_VALUE) return false;
	LARGE_INTEGER z; GetFileSizeEx(h, &z); bool ok = (u64)z.QuadPart == e.Raw; u32 c = 0; std::vector<char> b(1 << 20); DWORD g = 0; while (ok && ReadFile(h, b.data(), (DWORD)b.size(), &g, 0) && g) c = crc32(c, (Bytef*)b.data(), g);
	CloseHandle(h); return ok && c == e.Crc;
}
static bool Extract(HANDLE exe, const Entry& e, const W& to, u64& done, u64 total)
{
	W tmp = to + L".part"; HANDLE o = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (o == INVALID_HANDLE_VALUE) return false;
	std::vector<unsigned char> in(1 << 20), out(1 << 20); z_stream z = {}; if (e.Method) inflateInit2(&z, -15); u64 at = e.At, left = e.Packed; u32 crc = 0; u64 made = 0; bool ok = true; DWORD g;
	while (ok && left && !Stop)
	{
		DWORD n = (DWORD)std::min<u64>(left, in.size()); ok = ReadAt(exe, at, in.data(), n); at += n; left -= n; if (!ok) break;
		if (!e.Method) { crc = crc32(crc, in.data(), n); made += n; ok = WriteFile(o, in.data(), n, &g, 0) && g == n; done += n; }
		else
		{
			z.next_in = in.data(); z.avail_in = n;
			do { z.next_out = out.data(); z.avail_out = (uInt)out.size(); int k = inflate(&z, Z_NO_FLUSH); if (k != Z_OK && k != Z_STREAM_END && k != Z_BUF_ERROR) { ok = false; break; } DWORD m = (DWORD)(out.size() - z.avail_out); crc = crc32(crc, out.data(), m); made += m; if (m) ok = WriteFile(o, out.data(), m, &g, 0) && g == m; done += m; } while (ok && z.avail_out == 0);
		}
		Tell(L"Unpacking the project", total ? (double)done / total : 0);
	}
	if (e.Method) inflateEnd(&z);
	CloseHandle(o); if (Stop || !ok || crc != e.Crc || made != e.Raw) { DeleteFileW(tmp.c_str()); return false; }
	return MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
static bool PlainAscii(const W& s) { for (wchar_t c : s) if (c < 33 || c > 126) return false; return true; }
static bool Unpack(S& id)
{
	wchar_t self[32768]; GetModuleFileNameW(0, self, 32768); HANDLE h = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); LARGE_INTEGER size; Footer f; bool ok = h != INVALID_HANDLE_VALUE && GetFileSizeEx(h, &size) && ReadAt(h, size.QuadPart - sizeof(f), &f, sizeof(f)) && !memcmp(f.Magic, "BFPAYLD2", 8);
	if (!ok) { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); return Fail(L"This download is incomplete", L"The game files inside this .exe are missing or cut off. Download it again.", S(), ActNone); }
	std::vector<char> ix((size_t)(size.QuadPart - sizeof(f) - f.Index)); if (!ReadAt(h, f.Index, ix.data(), (DWORD)ix.size()) || crc32(0, (Bytef*)ix.data(), (uInt)ix.size()) != f.Id) { CloseHandle(h); return Fail(L"This download is damaged", L"The list of game files inside this .exe does not add up. Download it again.", S(), ActNone); }
	std::vector<Entry> all; const char* p = ix.data(); for (u32 i = 0; i < f.Count; i++) { uint16_t n; memcpy(&n, p, 2); p += 2; Entry e; e.Path = Wide(S(p, n)); p += n; memcpy(&e.At, p, 8); memcpy(&e.Packed, p + 8, 8); memcpy(&e.Raw, p + 16, 8); memcpy(&e.Crc, p + 24, 4); e.Method = p[28]; e.Part = (unsigned char)p[29]; p += 30; all.push_back(e); }
	std::vector<DataFile> data(1 + (unsigned char)*p++); for (size_t i = 1; i < data.size(); i++) { size_t n = (unsigned char)*p++; data[i].Name = Wide(S(p, n)); p += n; memcpy(&data[i].Size, p, 8); p += 8; }
	struct Closer { std::vector<DataFile>& D; ~Closer() { for (auto& d : D) if (d.File != INVALID_HANDLE_VALUE) CloseHandle(d.File); } };
	char hex[16]; sprintf(hex, "%08x", (unsigned)f.Id); id = hex; S had = GetState("payload"); bool same = had == id; u64 done = 0;
	if (!same)
	{
		ULARGE_INTEGER avail = {}; MakeDirs(Root); if (GetDiskFreeSpaceExW(Root.c_str(), &avail, 0, 0) && avail.QuadPart < 2 * f.Raw + (2ull << 30)) { CloseHandle(h); return Fail(L"Not enough free space", L"Free up space on the drive that holds " + Root + L", then try again. Unreal also needs room for the imported game, so leave at least 20 GB."); }
	}
	// Same version: only bring back what is missing, so edits made in Unreal or in the code are never undone.
	std::vector<bool> need(data.size()), have(all.size()); Tell(L"Checking the game files");
	for (size_t i = 0; i < all.size(); i++) { if (Stop) { CloseHandle(h); return false; } W to = Root + L"\\" + all[i].Path; have[i] = IsFile(to) && (same || FileMatches(to, all[i])); if (!have[i]) need[all[i].Part] = true; }
	{
		Closer closer{ data }; if (!GetData(data, need, self)) { CloseHandle(h); return false; }
		for (size_t i = 0; i < all.size(); i++)
		{
			if (Stop) { CloseHandle(h); return false; }
			const Entry& e = all[i]; W to = Root + L"\\" + e.Path; if (have[i]) { done += e.Raw; continue; }
			if (IsFile(to) && !had.empty() && e.Raw < (4u << 20)) { W old = Root + L"\\Saved\\LauncherBackup\\" + Wide(had) + L"\\" + e.Path; MakeDirs(Parent(old)); CopyFileW(to.c_str(), old.c_str(), TRUE); }
			MakeDirs(Parent(to)); SetLastError(0);
			if (!Extract(e.Part ? data[e.Part].File : h, e, to, done, f.Raw))
			{
				DWORD err = GetLastError(); CloseHandle(h); if (Stop) return false;
				if (!err && e.Part) { W bad = data[e.Part].Path; if (data[e.Part].Fetched) { CloseHandle(data[e.Part].File); data[e.Part].File = INVALID_HANDLE_VALUE; DeleteFileW(bad.c_str()); } return Fail(L"A game file is damaged", bad + L" does not add up. Try again, or download the game again."); }
				wchar_t b[64]; swprintf(b, 64, L" (Windows error %lu)", err); return Fail(L"Could not write the game files", L"Writing " + to + L" failed" + b + L". Close Unreal if it is open, check the free space, then try again.");
			}
		}
	}
	// Everything is unpacked now, so the downloaded copies can go, also those a stopped run left behind.
	for (size_t i = 1; i < data.size(); i++) { W d = Root + L"\\Saved\\Download\\" + data[i].Name; DeleteFileW(d.c_str()); DeleteFileW((d + L".part").c_str()); }
	CloseHandle(h); if (!same) SetState("payload", id); return true;
}

// ---------------------------------------------------------------- 2. find Unreal
struct Found { W Dir; int Major = 0, Minor = 0; W Id; };
static bool Inspect(W d, Found& f)
{
	while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
	std::replace(d.begin(), d.end(), L'/', L'\\');
	for (int up = 0; up < 5 && !d.empty(); up++, d = Parent(d)) if (IsFile(d + L"\\Engine\\Binaries\\Win64\\UnrealEditor.exe"))
	{
		S v = ReadAll(d + L"\\Engine\\Build\\Build.version"); auto num = [&](const char* k) { size_t i = v.find(k); if (i == S::npos) return 0; i = v.find(':', i); return i == S::npos ? 0 : atoi(v.c_str() + i + 1); };
		f.Dir = d; f.Major = num("\"MajorVersion\""); f.Minor = num("\"MinorVersion\""); return true;
	}
	return false;
}
static W RegText(HKEY root, const W& key, const wchar_t* name) { wchar_t b[2048]; DWORD n = sizeof(b); return RegGetValueW(root, key.c_str(), name, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, 0, b, &n) == ERROR_SUCCESS ? W(b) : W(); }
static std::vector<Found> Engines()
{
	std::vector<Found> v; auto add = [&](const W& d, const W& id = W()) { Found f; if (d.empty() || !Inspect(d, f)) return; f.Id = id; for (auto& o : v) if (!_wcsicmp(o.Dir.c_str(), f.Dir.c_str())) return; v.push_back(f); };
	add(Env(L"BLACKFERN_ENGINE")); add(Wide(GetState("engine")));
	HKEY k; const wchar_t* base = L"SOFTWARE\\EpicGames\\Unreal Engine"; if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, base, 0, KEY_READ | KEY_WOW64_64KEY, &k) == ERROR_SUCCESS) { wchar_t n[256]; for (DWORD i = 0, c = 256; RegEnumKeyExW(k, i, n, &c, 0, 0, 0, 0) == ERROR_SUCCESS; i++, c = 256) add(RegText(HKEY_LOCAL_MACHINE, W(base) + L"\\" + n, L"InstalledDirectory")); RegCloseKey(k); }
	S d = ReadAll(Env(L"ProgramData") + L"\\Epic\\UnrealEngineLauncher\\LauncherInstalled.dat"); for (size_t i = 0; (i = d.find("\"InstallLocation\"", i)) != S::npos;) { i = d.find('"', d.find(':', i)); if (i == S::npos) break; S s; for (i++; i < d.size() && d[i] != '"'; i++) { if (d[i] == '\\' && i + 1 < d.size()) i++; s += d[i]; } add(Wide(s)); }
	if (RegOpenKeyExW(HKEY_CURRENT_USER, L"SOFTWARE\\Epic Games\\Unreal Engine\\Builds", 0, KEY_READ, &k) == ERROR_SUCCESS) { wchar_t n[256], b[2048]; DWORD t; for (DWORD i = 0, c = 256, z = sizeof(b) - 2; RegEnumValueW(k, i, n, &c, 0, &t, (BYTE*)b, &z) == ERROR_SUCCESS; i++, c = 256, z = sizeof(b) - 2) if (t == REG_SZ) { b[z / 2] = 0; add(b, n); } RegCloseKey(k); }
	DWORD drives = GetLogicalDrives(); for (int i = 2; i < 26; i++) if (drives >> i & 1) { W r(1, wchar_t(L'A' + i)); r += L":\\"; if (GetDriveTypeW(r.c_str()) != DRIVE_FIXED) continue; for (const wchar_t* s : { L"Program Files\\Epic Games\\UE_5.9", L"Epic Games\\UE_5.9", L"Epic\\UE_5.9", L"Games\\UE_5.9", L"UE_5.9", L"Unreal\\UE_5.9" }) add(r + s); }
	return v;
}
static W Ver(const Found& f) { wchar_t b[32]; swprintf(b, 32, L"%d.%d", f.Major, f.Minor); return b; }
static bool FindEngine()
{
	Tell(L"Looking for Unreal Engine 5.9"); Found pick;
	if (!ChosenEngine.empty())
	{
		if (!Inspect(ChosenEngine, pick)) { W c = ChosenEngine; ChosenEngine.clear(); return Fail(L"That folder is not an Unreal Engine", L"Choose the folder that contains Engine, usually named UE_5.9. You chose " + c + L".", S(), ActEngine); }
	}
	else
	{
		auto all = Engines(); W seen; const Found* best = 0; for (auto& f : all) { if (f.Major == WantMajor && f.Minor == WantMinor) { pick = f; break; } if (!seen.empty()) seen += L", "; seen += Ver(f); if (f.Major == WantMajor && f.Minor >= 5 && (!best || f.Minor > best->Minor)) best = &f; }
		if (pick.Dir.empty() && !Inspect(Wide(GetState("chosen")), pick)) // an engine picked by hand earlier stays picked until 5.9 turns up
		{
			if (all.empty()) return Fail(L"Unreal Engine 5.9 was not found", L"Install Unreal Engine 5.9 from the Epic Games Launcher (Unreal Engine, Library), then try again. If it is already installed, choose its folder, usually named UE_5.9.", S(), ActEngine);
			return Fail(L"Unreal Engine 5.9 was not found", L"This PC has Unreal " + seen + L". The game is made for 5.9, which you can install from the Epic Games Launcher. " + (best ? W(L"You can also try ") + Ver(*best) + L", but it may not compile." : W()), S(), ActEngine, best ? best->Dir : W(), best ? Ver(*best) : W());
		}
	}
	Engine = pick.Dir; SetState("engine", Utf8(Engine)); if (!ChosenEngine.empty()) SetState("chosen", Utf8(Engine)); Note(StepEngine, L"Unreal " + Ver(pick));
	W up = Root + L"\\Blackfern.uproject"; S j = ReadAll(up); size_t a = j.find("\"EngineAssociation\""); if (a != S::npos) { a = j.find('"', j.find(':', a)); size_t b = j.find('"', a + 1); S want = Utf8(pick.Id.empty() ? Ver(pick) : pick.Id); if (b != S::npos && j.substr(a + 1, b - a - 1) != want) { j.replace(a + 1, b - a - 1, want); WriteAll(up, j); } }
	return true;
}

// ---------------------------------------------------------------- 3. compile
static S ErrorLines(const S& log, size_t most)
{
	std::vector<S> v; auto all = Lines(log); S stack; int depth = 0;
	for (auto& line : all)
	{
		S l = line; for (int i = 0; i < 2 && !l.empty() && l[0] == '[' && l.size() > 1 && (isdigit((unsigned char)l[1]) || l[1] == ' '); i++) { size_t e = l.find(']'); if (e == S::npos) break; l.erase(0, e + 1); } // [time][frame]
		size_t c = l.find("[Callstack]"); if (c != S::npos && Has(l, "UnknownFunction")) { size_t b = l.find("0x", c), a = b == S::npos ? b : l.find(' ', b), e = l.find('!', c); if (a != S::npos && e != S::npos && a < e && depth++ < 14) stack += (stack.empty() ? "Call stack: " : " < ") + l.substr(a + 1, e - a - 1); continue; }
		if (Has(l, ": error") || Has(l, "fatal error") || Has(l, "error C") || Has(l, "error LNK") || Has(l, "Error: ") || Has(l, "ERROR: ") || Has(l, "Unhandled exception") || Has(l, "must be installed")) if (std::find(v.begin(), v.end(), l) == v.end()) v.push_back(l);
	}
	S o; if (v.empty()) for (size_t i = all.size() > 25 ? all.size() - 25 : 0; i < all.size(); i++) o += all[i] + "\r\n"; else for (size_t i = 0; i < v.size() && i < most; i++) o += v[i] + "\r\n"; return stack.empty() ? o : o + stack + "\r\n";
}
static S UnrealLog(DWORD code) { char b[96]; sprintf(b, "UnrealEditor.exe ended with code %lu (0x%08lX).\r\n", code, code); S log = ReadAll(Root + L"\\Saved\\Logs\\Blackfern.log", 4u << 20); return b + (log.empty() ? S("It wrote no log file.\r\n") : ErrorLines(log, 40)); }
// Unreal replaces a material that does not compile with grey squares and only says so in its log.
static S MaterialErrors()
{
	S o; int left = 0, n = 0; for (auto& l : Lines(ReadAll(Root + L"\\Saved\\Logs\\Blackfern.log", 32u << 20))) { if (Has(l, "Failed to compile Material")) left = 4; else if (left && Has(l, "[") && Has(l, "]Log")) left = 0; if (left && n < 60 && !l.empty()) { o += l + "\r\n"; left--; n++; } }
	return o;
}
static bool HaveCompiler()
{
	W pf = Env(L"ProgramFiles(x86)"), v = pf + L"\\Microsoft Visual Studio\\Installer\\vswhere.exe"; if (!IsFile(v)) return false;
	Run r = Execute(L"\"" + v + L"\" -products * -prerelease -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath", Root, W(), [](const S&) {}, true, L"check"); return Has(r.Out, ":\\");
}
static bool Compile()
{
	Tell(L"Checking for the C++ compiler");
	if (!SkipStudio && !HaveCompiler()) return Stop ? false : Fail(L"Visual Studio's C++ tools are missing", L"Unreal needs them to compile this game. Install Visual Studio (the free Community edition is fine) and tick \"Game development with C++\", then try again.", S(), ActStudio);
	Tell(L"Unreal is compiling the game. The first time takes several minutes.");
	W cmd = L"cmd.exe /d /s /c \"\"" + Engine + L"\\Engine\\Build\\BatchFiles\\Build.bat\" BlackfernEditor Win64 Development -Project=\"" + Root + L"\\Blackfern.uproject\" -WaitMutex\"";
	Run r = Execute(cmd, Root, LogDir() + L"\\compile.log", [](const S& l) { int a = 0, b = 0; if (sscanf(l.c_str(), "[%d/%d]", &a, &b) == 2 && b > 0) { wchar_t t[64]; swprintf(t, 64, L"%d of %d", a, b); { Guard g; Part = (double)a / b; StepNote[StepCompile] = t; } } }, true, L"compile");
	if (Stop) return false;
	if (!r.Started) return Fail(L"Could not start Unreal's build tool", L"Unreal's Build.bat did not start. Verify the engine in the Epic Games Launcher, then try again.");
	if (r.Code)
	{
		if (Has(r.Out, "Live Coding is active") || Has(r.Out, "LNK1104")) return Fail(L"Unreal is already open", L"Close every Unreal Editor window, including a running game, then try again.", ErrorLines(r.Out, 20));
		if (Has(r.Out, "must be installed in order to build") || Has(r.Out, "Unable to find valid") || Has(r.Out, "No available toolchain") || Has(r.Out, "Could not find NetFxSDK")) return Fail(L"Unreal needs more C++ tools", L"Visual Studio is here, but a part that Unreal needs is missing. Open Visual Studio Installer, choose Modify, tick \"Game development with C++\" with its Unreal Engine options, then try again. Copy errors shows which part is missing.", ErrorLines(r.Out, 20));
		S e = ErrorLines(r.Out, 40); int n = 0; for (auto& l : Lines(e)) n += Has(l, "error") || Has(l, "ERROR"); wchar_t b[32]; swprintf(b, 32, L"%d", n);
		return Fail(L"The code did not compile", L"Unreal reported " + (n ? W(b) + (n == 1 ? L" error" : L" errors") : W(L"a problem")) + L". Press Copy errors and paste them to Claude, who can fix the code.", e);
	}
	Note(StepCompile, L"Done"); return true;
}

// ---------------------------------------------------------------- 4. let Unreal import everything and build the map
static W MapFile() { return Root + L"\\Content\\Blackfern\\Maps\\L_Blackfern.umap"; }
static ULONGLONG ReportSeen = 0, LeastMemory = 0;
static u64 Memory(bool total) { MEMORYSTATUSEX m = { sizeof(m) }; GlobalMemoryStatusEx(&m); return total ? m.ullTotalPageFile : m.ullAvailPageFile; } // what Windows can give out: RAM and page file
static S MemoryLine() { MEMORYSTATUSEX m = { sizeof(m) }; GlobalMemoryStatusEx(&m); char b[200]; sprintf(b, "Memory: %.1f GB RAM. With the page file Windows can give out %.1f GB; the least that was left is %.1f GB.\r\n", m.ullTotalPhys / 1073741824., m.ullTotalPageFile / 1073741824., LeastMemory / 1073741824.); return b; }
// How careful Unreal has to be: 0 as usual, 1 few shader compilers at a time, 2 also without the shapes for bounced light, which need the most memory.
static int Care(const S& id) { S v = GetState("care"); return v.compare(0, id.size() + 1, id + ":") == 0 ? std::max(0, std::min(2, atoi(v.c_str() + id.size() + 1))) : 0; }
static W CareFlags(int care)
{
	SYSTEM_INFO n; GetNativeSystemInfo(&n); int cores = std::max(1, (int)n.dwNumberOfProcessors), most = std::max(1, cores / 2), fit = std::max(2, (int)((double)Memory(false) / 1073741824. - 10) / 2), use = std::min(most, care ? 2 : fit); W o;
	if (use < most) { wchar_t b[220]; swprintf(b, 220, L"[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=%d,[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=%d", cores - use, 100 * (cores - use) / cores); o = b; }
	if (care > 1) for (const wchar_t* k : { L"r.GenerateMeshDistanceFields=False", L"r.MeshCardRepresentation=0", L"r.DynamicGlobalIlluminationMethod=2", L"r.ReflectionMethod=2" }) o += (o.empty() ? L"" : L",") + W(L"[/Script/Engine.RendererSettings]:") + k;
	return o.empty() ? o : L" -ini:Engine:" + o;
}
static int SavedAssets() { S s = ReadAll(Root + L"\\Saved\\BlackfernImported.json"); return (int)std::count(s.begin(), s.end(), '\n'); }
static void WatchMap()
{
	LeastMemory = std::min(LeastMemory, (ULONGLONG)Memory(false));
	// The report is written last, after everything is saved. If Unreal then hangs while closing, end it.
	if (!ReportSeen) { if (IsFile(Root + L"\\Saved\\BlackfernBuildReport.txt")) ReportSeen = GetTickCount64(); }
	else if (GetTickCount64() - ReportSeen > 60000) { Guard g; if (Job) TerminateJobObject(Job, 0); }
	S s = ReadAll(Root + L"\\Saved\\BlackfernProgress.txt", 4096); int a = 0, b = 0; if (sscanf(s.c_str(), "%d/%d", &a, &b) != 2 || b <= 0) return; size_t k = s.find(' '); W what = k == S::npos ? W() : Wide(s.substr(k + 1)); while (!what.empty() && what.back() < 33) what.pop_back();
	wchar_t t[64]; swprintf(t, 64, L"%d of %d", a, b); Guard g; Part = (double)a / b; StepNote[StepMap] = t; if (!what.empty()) Status = L"Unreal is working on: " + what + L". It can look frozen for a while, and its window closes by itself when it is done.";
}
static bool BuildMap(const S& id)
{
	if (IsFile(MapFile()) && GetState("map") == id) { Note(StepMap, L"Done"); return true; }
	S report, bad, earlier; int n = 0; Run r;
	for (int start = 1;; start++)
	{
		int care = Care(id), before = SavedAssets(); ReportSeen = 0; LeastMemory = ~0ull; for (const wchar_t* f : { L"BlackfernProgress.txt", L"BlackfernBuildReport.txt", L"Autosaves\\PackageRestoreData.json" }) if (f[0] == L'B' || start > 1 || !IsFile(MapFile())) DeleteFileW((Root + L"\\Saved\\" + f).c_str()); // the last one makes Unreal ask about the crash before it starts
		if (start == 1) Tell(L"Unreal is opening to import the game and build the map. Its window closes by itself, so leave it open. This happens once and can take a long time.");
		else { wchar_t t[220]; swprintf(t, 220, L"Unreal stopped, so it is being started again (start %d). Everything it finished is kept. You can close its crash window.", start); Tell(t); }
		r = Execute(L"\"" + Engine + L"\\Engine\\Binaries\\Win64\\UnrealEditor.exe\" \"" + Root + L"\\Blackfern.uproject\"" + CareFlags(care), Root, W(), [](const S&) {}, false, L"build", WatchMap);
		if (Stop) return false;
		if (!r.Started) return Fail(L"Could not start Unreal", L"UnrealEditor.exe did not start. Verify the engine in the Epic Games Launcher, then try again.");
		report = ReadAll(Root + L"\\Saved\\BlackfernBuildReport.txt"); if (!report.empty()) break;
		S at = ReadAll(Root + L"\\Saved\\BlackfernProgress.txt", 4096), sum = MemoryLine() + (at.empty() ? S("It stopped before the import began.\r\n") : "It was working on: " + at + "\r\n"), e; char b[160]; int after = SavedAssets(); bool on = after > before;
		sprintf(b, "Start %d, care %d, %d assets finished before and %d after.\r\n", start, care, before, after); sum = b + sum; e = earlier + sum + UnrealLog(r.Code); earlier += sum; WriteAll(LogDir() + L"\\map" + std::to_wstring(start) + L".log", e);
		// Closed by hand, or stuck at the same place with every precaution taken: ask for help. Otherwise carry on, more carefully.
		if (r.Code == 0) return Fail(L"The map was not built", L"Unreal was closed before it finished. Try again: work already done is kept.", e);
		if (start >= 8 || (care == 2 && !on)) return LeastMemory < (3ull << 29) ? Fail(L"Unreal ran out of memory", L"Close other programs, above all the browser and games, then try again: work already done is kept. If it keeps happening, press Copy errors and paste them to Claude.", e) : Fail(L"The map was not built", L"Unreal keeps stopping at the same place. Press Copy errors and paste them to Claude.", e);
		if (!care || !on) SetState("care", id + ":" + std::to_string(std::min(2, care + 1)));
	}
	for (auto& l : Lines(report)) if (l.compare(0, 7, "PROBLEM") == 0) { bad += l + "\r\n"; n++; }
	if (!IsFile(MapFile())) return Fail(L"The map was not built", L"Unreal finished, but the map is missing. Press Copy errors and paste them to Claude.", bad + UnrealLog(r.Code));
	if (Care(id) == 2) { n++; bad += "Unreal kept stopping while it prepared the lighting (care 2), so the game runs with simpler bounced light.\r\n" + MemoryLine(); }
	if (Has(bad, "PROBLEM  map: ") || Has(bad, "the C++ module is not loaded")) return Fail(L"The map was not built", L"Unreal could not create or save the map. Try again. If it keeps happening, press Copy errors and paste them to Claude.", bad + UnrealLog(r.Code));
	S grey = MaterialErrors(); if (!grey.empty()) { n++; bad += "Materials that did not compile:\r\n" + grey; }
	SetState("map", id); if (n) Notes = bad;
	wchar_t b[48]; swprintf(b, 48, n == 1 ? L"%d problem" : L"%d problems", n); Note(StepMap, n ? b : L"Done"); return true;
}

// ---------------------------------------------------------------- 5. open the game
struct Seek { DWORD Pid; bool Seen; };
static BOOL CALLBACK SeekWindow(HWND h, LPARAM p) { Seek* s = (Seek*)p; DWORD id = 0; GetWindowThreadProcessId(h, &id); RECT r; wchar_t c[64] = L""; GetClassNameW(h, c, 64); if (id == s->Pid && IsWindowVisible(h) && GetWindowRect(h, &r) && r.right - r.left >= 640 && !wcsstr(c, L"Splash")) s->Seen = true; return !s->Seen; }
static bool OpenGame(const S& id)
{
	// Shader errors of the last game would be overwritten now, so keep them next to the other logs.
	S grey = MaterialErrors(); if (!grey.empty()) WriteAll(LogDir() + L"\\materials.log", grey);
	LeastMemory = Memory(false); Tell(L"Opening the main menu. The first start is slow while Unreal prepares the graphics.");
	auto env = EnvBlock(L"play"); W cmd = L"\"" + Engine + L"\\Engine\\Binaries\\Win64\\UnrealEditor.exe\" \"" + Root + L"\\Blackfern.uproject\" -game" + CareFlags(Care(id)); std::vector<wchar_t> c(cmd.begin(), cmd.end()); c.push_back(0); STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
	if (!CreateProcessW(0, c.data(), 0, 0, FALSE, CREATE_UNICODE_ENVIRONMENT, env.data(), Root.c_str(), &si, &pi)) return Fail(L"Could not start the game", L"UnrealEditor.exe did not start. Verify the engine in the Epic Games Launcher, then try again.");
	AllowSetForegroundWindow(pi.dwProcessId); Seek s = { pi.dwProcessId, false }; bool over = false;
	while (!Stop && !s.Seen && !over) { LeastMemory = std::min(LeastMemory, (ULONGLONG)Memory(false)); over = WaitForSingleObject(pi.hProcess, 400) == WAIT_OBJECT_0; EnumWindows(SeekWindow, (LPARAM)&s); PostMessageW(Wnd, MsgUpdate, 0, 0); }
	DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
	if (over && !s.Seen) return Fail(L"The game closed while starting", L"Press Copy errors and paste them to Claude, or try again.", MemoryLine() + UnrealLog(code));
	return !Stop;
}
static DWORD WINAPI Work(void*)
{
	CoInitializeEx(0, COINIT_APARTMENTTHREADED); S id; bool ok = false;
	do { Begin(StepUnpack); if (!Unpack(id)) break; Note(StepUnpack, L"Done"); Begin(StepEngine); if (!FindEngine()) break; Begin(StepCompile); if (!Compile()) break; Begin(StepMap); if (!BuildMap(id)) break; Begin(StepOpen); if (!OpenGame(id)) break; ok = true; } while (0);
	if (ok) { Guard g; Finished = true; Current = Steps; Part = 1; StepNote[StepOpen] = L"Done"; Status = Notes.empty() ? L"The game is running. This window closes by itself." : L"The game is running, but Unreal had trouble with some parts of it. Press Copy errors and paste them to Claude."; }
	CoUninitialize(); PostMessageW(Wnd, MsgDone, 0, 0); return 0;
}

// ---------------------------------------------------------------- window
static HFONT FTitle, FBody, FBold, FSmall; static HWND BMain, BSecond, BLogs; static HBRUSH Back;
static const COLORREF CBack = RGB(14, 18, 16), CPanel = RGB(24, 30, 27), CInk = RGB(232, 236, 230), CDim = RGB(146, 156, 148), CFaint = RGB(84, 94, 87), CRec = RGB(236, 118, 54), CGood = RGB(126, 188, 140), CBad = RGB(240, 110, 96);
static int Px(int v) { return MulDiv(v, Dpi, 96); }
static HFONT MakeFont(int px, int weight) { return CreateFontW(-Px(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); }
static void Label(HWND b, const wchar_t* t, bool show) { wchar_t o[128]; GetWindowTextW(b, o, 128); if (wcscmp(o, t)) SetWindowTextW(b, t); if (!!IsWindowVisible(b) != show) ShowWindow(b, show ? SW_SHOW : SW_HIDE); InvalidateRect(b, 0, FALSE); }
static void Buttons()
{
	Guard g; const wchar_t* m = L"Cancel"; const wchar_t* s = L""; static wchar_t alt[64];
	if (Failed) { m = Trouble.What == ActNone ? L"Close" : L"Try again"; if (!Trouble.Details.empty()) s = L"Copy errors"; else if (Trouble.What == ActEngine) s = L"Choose folder"; else if (Trouble.What == ActStudio) s = L"Get Visual Studio"; }
	else if (Finished) { m = L"Close"; if (!Notes.empty()) s = L"Copy errors"; }
	else if (Asking) { m = L"Keep going"; s = L"Stop"; }
	const wchar_t* l = L"Open log folder"; if (Failed && !Trouble.OtherEngine.empty()) { swprintf(alt, 64, L"Try %ls", Trouble.OtherVersion.c_str()); l = alt; } else if (Failed && Trouble.What == ActStudio) l = L"Try anyway";
	Label(BMain, m, true); Label(BSecond, *s ? s : L" ", *s != 0); Label(BLogs, l, l != W(L"Open log folder") || IsDir(LogDir()));
}
static void Place() { int w = Px(620), y = Px(422), h = Px(36); MoveWindow(BMain, w - Px(32 + 128), y, Px(128), h, TRUE); MoveWindow(BSecond, w - Px(32 + 128 + 12 + 156), y, Px(156), h, TRUE); MoveWindow(BLogs, Px(32), y, Px(148), h, TRUE); }
static void Start() { { Guard g; Failed = Finished = false; Trouble = Problem(); Notes.clear(); Part = -1; Status = L"Starting"; for (auto& n : StepNote) n.clear(); Current = 0; } Stop = Asking = false; if (Thread) CloseHandle(Thread); Thread = CreateThread(0, 0, Work, 0, 0, 0); Buttons(); InvalidateRect(Wnd, 0, FALSE); }
static void CopyText(const S& s) { W w = Wide(s); if (!OpenClipboard(Wnd)) return; EmptyClipboard(); HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * 2); memcpy(GlobalLock(h), w.c_str(), (w.size() + 1) * 2); GlobalUnlock(h); SetClipboardData(CF_UNICODETEXT, h); CloseClipboard(); }
static bool PickFolder(W& out) { IFileDialog* d = 0; bool ok = false; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, 0, CLSCTX_ALL, IID_IFileDialog, (void**)&d))) return false; DWORD o; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM); d->SetTitle(L"Choose your Unreal Engine 5.9 folder"); IShellItem* i = 0; if (SUCCEEDED(d->Show(Wnd)) && SUCCEEDED(d->GetResult(&i))) { PWSTR p = 0; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; ok = true; CoTaskMemFree(p); } i->Release(); } d->Release(); return ok; }
static void Text(HDC dc, const W& s, HFONT f, COLORREF c, int x, int y, int w, int h, UINT fmt) { SelectObject(dc, f); SetTextColor(dc, c); RECT r = { Px(x), Px(y), Px(x + w), Px(y + h) }; DrawTextW(dc, s.c_str(), (int)s.size(), &r, fmt | DT_NOPREFIX); }
static void Fill(HDC dc, int x, int y, int w, int h, COLORREF c) { RECT r = { x, y, x + w, y + h }; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void Dot(HDC dc, int cx, int cy, int r, COLORREF c, bool full) { HPEN p = CreatePen(PS_SOLID, std::max(1, Px(2) * 2 / 3), c); HBRUSH b = full ? CreateSolidBrush(c) : (HBRUSH)GetStockObject(NULL_BRUSH); HGDIOBJ a = SelectObject(dc, p), d = SelectObject(dc, b); Ellipse(dc, Px(cx - r), Px(cy - r), Px(cx + r) + 1, Px(cy + r) + 1); SelectObject(dc, a); SelectObject(dc, d); DeleteObject(p); if (full) DeleteObject(b); }
static void Paint(HDC dc, int W_, int H_)
{
	Guard g; Fill(dc, 0, 0, W_, H_, CBack); SetBkMode(dc, TRANSPARENT);
	Text(dc, L"Blackfern", FTitle, CInk, 32, 22, 400, 44, DT_LEFT | DT_SINGLELINE); Text(dc, L"Opens the game in Unreal Engine 5.9", FBody, CDim, 33, 66, 500, 24, DT_LEFT | DT_SINGLELINE);
	for (int i = 0; i < Steps; i++)
	{
		int y = 108 + i * 34; bool now = i == Current, done = i < Current; COLORREF c = done ? CGood : now ? (Failed ? CBad : CRec) : CFaint; Dot(dc, 41, y + 12, 5, c, done || now);
		Text(dc, StepName[i], now ? FBold : FBody, done || now ? CInk : CDim, 62, y, 330, 24, DT_LEFT | DT_SINGLELINE | DT_VCENTER); W n = StepNote[i];
		if (now && !Failed && StepStart) { ULONGLONG t = (GetTickCount64() - StepStart) / 1000; if (t >= 3) { wchar_t b[32]; swprintf(b, 32, L"%d:%02d", (int)(t / 60), (int)(t % 60)); n = n.empty() ? W(b) : n + L"   " + b; } }
		if (now && Failed) n = L"Stopped";
		Text(dc, n, FSmall, now ? (Failed ? CBad : CRec) : CDim, 388, y, 200, 24, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
	}
	if (Asking && !Failed && !Finished) { Text(dc, L"Stop setting up the game?", FBold, CInk, 32, 292, 556, 24, DT_LEFT | DT_SINGLELINE); Text(dc, L"Finished work is kept, and the next run carries on from there.", FBody, CInk, 32, 318, 556, 72, DT_LEFT | DT_WORDBREAK); }
	else if (Failed) { Text(dc, Trouble.Title, FBold, CBad, 32, 292, 556, 24, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS); Text(dc, Trouble.Body, FBody, CInk, 32, 318, 556, 92, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS); }
	else
	{
		Fill(dc, Px(32), Px(294), Px(556), Px(4), CPanel); int full = Px(556); if (Part >= 0) Fill(dc, Px(32), Px(294), (int)(full * std::min(1., Part)), Px(4), Finished ? CGood : CRec); else { int w = full / 4, x = (int)((GetTickCount64() / 4) % (full + w)) - w; int a = std::max(0, x), b = std::min(full, x + w); if (b > a) Fill(dc, Px(32) + a, Px(294), b - a, Px(4), CRec); }
		Text(dc, Status, FBody, CInk, 32, 314, 556, 72, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS); Text(dc, Root, FSmall, CFaint, 32, 388, 556, 20, DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS);
	}
}
static void DrawButton(DRAWITEMSTRUCT* d)
{
	wchar_t t[128]; GetWindowTextW(d->hwndItem, t, 128); bool main = d->CtlID == IdMain && (Failed || Finished || Asking), down = d->itemState & ODS_SELECTED, focus = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT); FillRect(d->hDC, &d->rcItem, Back);
	COLORREF c = main ? CRec : CPanel; if (down) c = RGB(GetRValue(c) * 4 / 5, GetGValue(c) * 4 / 5, GetBValue(c) * 4 / 5); HBRUSH b = CreateSolidBrush(c); HPEN p = CreatePen(PS_SOLID, focus ? Px(2) : 1, focus ? CInk : main ? c : CFaint); HGDIOBJ a = SelectObject(d->hDC, b), e = SelectObject(d->hDC, p);
	RoundRect(d->hDC, d->rcItem.left, d->rcItem.top, d->rcItem.right, d->rcItem.bottom, Px(8), Px(8)); SelectObject(d->hDC, a); SelectObject(d->hDC, e); DeleteObject(b); DeleteObject(p); SetBkMode(d->hDC, TRANSPARENT); SetTextColor(d->hDC, main ? RGB(24, 12, 4) : CInk); SelectObject(d->hDC, main ? FBold : FBody); DrawTextW(d->hDC, t, -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
static void Fonts() { for (HFONT f : { FTitle, FBody, FBold, FSmall }) if (f) DeleteObject(f); FTitle = MakeFont(32, 600); FBody = MakeFont(15, 400); FBold = MakeFont(15, 600); FSmall = MakeFont(13, 400); }
static bool Running() { return Thread && WaitForSingleObject(Thread, 0) == WAIT_TIMEOUT; }
static void Quit(bool sure = false)
{
	if (!sure && Running() && !Failed && !Finished && Current >= StepCompile && Current < StepOpen) { Asking = true; Buttons(); SetFocus(BMain); InvalidateRect(Wnd, 0, FALSE); return; }
	Stop = true; { Guard g; if (Job) TerminateJobObject(Job, 1); } if (Thread) WaitForSingleObject(Thread, 5000); DestroyWindow(Wnd);
}
static void OnButton(int id)
{
	Problem p; bool failed, finished; { Guard g; p = Trouble; failed = Failed; finished = Finished; } if (Running() && failed) return;
	if (Asking && !failed && !finished && (id == IdMain || id == IdSecond)) { Asking = false; if (id == IdSecond) Quit(true); else { Buttons(); InvalidateRect(Wnd, 0, FALSE); } return; }
	if (id == IdMain) { if (failed && p.What != ActNone) Start(); else if (finished) DestroyWindow(Wnd); else Quit(); }
	if (id == IdSecond) { if (!p.Details.empty() || finished) { CopyText("Blackfern launcher: " + (failed ? Utf8(p.Title) : S("problems while building the map")) + "\r\n" + (failed ? p.Details : Notes)); SetWindowTextW(BSecond, L"Copied"); InvalidateRect(BSecond, 0, FALSE); } else if (p.What == ActEngine) { W d; if (PickFolder(d)) { ChosenEngine = d; Start(); } } else if (p.What == ActStudio) ShellExecuteW(Wnd, L"open", L"https://visualstudio.microsoft.com/downloads/", 0, 0, SW_SHOWNORMAL); }
	if (id == IdLogs) { if (failed && !p.OtherEngine.empty()) { ChosenEngine = p.OtherEngine; Start(); } else if (failed && p.What == ActStudio) { SkipStudio = true; Start(); } else ShellExecuteW(Wnd, L"open", LogDir().c_str(), 0, 0, SW_SHOWNORMAL); }
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	switch (m)
	{
	case WM_CREATE: Wnd = h; Fonts(); { auto mk = [&](int id) { return CreateWindowW(L"BUTTON", L" ", WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, 0, 0); }; BLogs = mk(IdLogs); BSecond = mk(IdSecond); BMain = mk(IdMain); } Place(); SetTimer(h, 1, 33, 0); return 0;
	case WM_TIMER: if (w == 1) { if (!Failed && !Finished) { RECT r = { 0, Px(100), Px(620), Px(412) }; InvalidateRect(h, &r, FALSE); } } else if (w == 2) DestroyWindow(h); return 0;
	case MsgUpdate: InvalidateRect(h, 0, FALSE); Buttons(); return 0;
	case MsgDone: InvalidateRect(h, 0, FALSE); Buttons(); if (Finished && Notes.empty()) SetTimer(h, 2, 6000, 0); if (Failed) { FlashWindow(h, TRUE); SetFocus(BMain); } return 0;
	case WM_ERASEBKGND: return 1;
	case WM_PAINT: { PAINTSTRUCT p; HDC dc = BeginPaint(h, &p); RECT r; GetClientRect(h, &r); HDC mem = CreateCompatibleDC(dc); HBITMAP b = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ o = SelectObject(mem, b); Paint(mem, r.right, r.bottom); BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY); SelectObject(mem, o); DeleteObject(b); DeleteDC(mem); EndPaint(h, &p); return 0; }
	case WM_DRAWITEM: DrawButton((DRAWITEMSTRUCT*)l); return TRUE;
	case WM_COMMAND: if (HIWORD(w) == BN_CLICKED) OnButton(LOWORD(w)); return 0;
	case WM_DPICHANGED: { Dpi = HIWORD(w); RECT* r = (RECT*)l; Fonts(); SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); Place(); return 0; }
	case WM_CLOSE: Quit(); return 0;
	case WM_DESTROY: PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
	HANDLE one = CreateMutexW(0, TRUE, L"BlackfernLauncher"); if (GetLastError() == ERROR_ALREADY_EXISTS) { HWND o = FindWindowW(L"BlackfernLauncher", 0); if (o) { ShowWindow(o, SW_RESTORE); SetForegroundWindow(o); } return 0; }
	InitializeCriticalSection(&Lock); CoInitializeEx(0, COINIT_APARTMENTTHREADED);
	// Unreal's tools dislike spaces and non-English letters in paths, so fall back to a plain folder when the user name has them.
	Root = Env(L"BLACKFERN_DIR"); if (Root.empty()) { Root = Env(L"LOCALAPPDATA") + L"\\Blackfern"; if (!PlainAscii(Root) || Root.size() < 12) Root = Env(L"SystemDrive") + L"\\Blackfern"; }
	HMODULE u = GetModuleHandleW(L"user32.dll"); auto sys = (UINT(WINAPI*)())(void*)GetProcAddress(u, "GetDpiForSystem"); Dpi = sys ? sys() : 96; Back = CreateSolidBrush(CBack);
	WNDCLASSEXW c = { sizeof(c) }; c.lpfnWndProc = Proc; c.hInstance = inst; c.hCursor = LoadCursorW(0, IDC_ARROW); c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); c.hIconSm = c.hIcon; c.hbrBackground = Back; c.lpszClassName = L"BlackfernLauncher"; RegisterClassExW(&c);
	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN; RECT r = { 0, 0, Px(620), Px(482) }; AdjustWindowRect(&r, style, FALSE); int w = r.right - r.left, h = r.bottom - r.top;
	CreateWindowExW(0, c.lpszClassName, AppName, style, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, 0, 0, inst, 0); ShowWindow(Wnd, SW_SHOW); Start();
	MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) if (!IsDialogMessageW(Wnd, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
	CoUninitialize(); (void)one; return 0;
}
