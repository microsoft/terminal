# Code Organization

## Rules

- **Follow the pattern of what you already see in the code**
- Try to package new ideas/components into libraries that have nicely defined interfaces
- Package new ideas into classes or refactor existing ideas into a class as you extend
- Each project should have a Unit test in a ut_ folder in its subdirectory (like `ut_host`)
- Functional tests should be in ft_ subdirectories (like `ft_host`)
- Group build files by output type, as in `/src/host/lib` and `/src/host/exe`.
- Try to place interfaces in an `inc` folder in an appropriate location
- Keep related libraries together, as in `/src/terminal/parser` and `/src/terminal/adapter`.

## Code Overview

Paths below start at the repository root. To build the solution, see the [build instructions](building.md).

* `/` – Contains [OpenConsole.slnx](../OpenConsole.slnx), the [README](../README.md), and the [contribution guide](../CONTRIBUTING.md).
* `/.config` – WinGet configurations for setting up a development machine and the .NET tool manifest for formatting XAML.
* `/.github` – Issue and pull request templates, reusable actions, and workflows that run checks on pull requests.
* `/.nuget` – Lists the NuGet package used to locate Visual Studio (`vswhere`).
* `/.vscode` – Recommended extensions, build tasks, and debug configurations for Visual Studio Code.
* `/build` – Build scripts, project rules, and pipeline definitions.
* `/dep` – dependencies that aren’t a part of the SDK
	* `/dep/Console` – files that are currently in the internal-only private SDK for the console but we’re working on opening
	* `/dep/NT` – some more structures from the DDK, sometimes internal-only/non-public we’re trying to remove.
	* `/dep/telemetry` – Private Microsoft telemetry headers
	* `/dep/Win32K` – private headers from the Windows windowing system that we’re trying to migrate off of
* `/doc` – Developer guides, [feature specifications](specs/), and [reference material](reference/).
* `/samples` – Examples of using ConPTY and writing pixel shaders.
* `/src` – Source code for Windows Terminal, the console host, and their shared libraries.
	* `/src/buffer` – Stores the text, character attributes, and cursor state used by the terminal and console host.
	* `/src/cascadia` – Windows Terminal application, settings, and controls.
		* `/src/cascadia/CascadiaPackage` – Packages Windows Terminal for deployment.
		* `/src/cascadia/TerminalApp` – Manages the application UI, including [tabs](../src/cascadia/TerminalApp/Tab.cpp) and [panes](../src/cascadia/TerminalApp/Pane.cpp).
		* `/src/cascadia/TerminalConnection` – Connects a terminal session to a process through ConPTY or to Azure Cloud Shell.
		* `/src/cascadia/TerminalControl` – Hosts the XAML terminal control, draws terminal output, and forwards user input.
		* `/src/cascadia/TerminalCore` – Maintains terminal state and processes input and output independently of the UI.
		* `/src/cascadia/TerminalSettingsEditor` – Implements the pages and controls in the Settings UI.
		* `/src/cascadia/TerminalSettingsModel` – Loads and validates settings, including profiles and key bindings.
		* `/src/cascadia/WindowsTerminal` – Creates the Win32 window that hosts the Windows Terminal application.
		* `/src/cascadia/WpfTerminalControl` – Provides a terminal control for WPF applications.
	* `/src/host` – Console host logic, including input, output, and selection. See the [host file overview](#host-file-overview) for individual files.
		* `/src/host/exe` – Entry point and project files for OpenConsole.exe.
		* `/src/host/lib` – Builds the console host as a static library.
		* `/src/host/ft_host` – Functional tests for console APIs, including double-byte character handling.
		* `/src/host/ft_uia` – UI Automation tests for the console window.
		* `/src/host/ut_host` – Unit tests for the console host.
	* `/src/inc` – Headers shared by the console host and other libraries.
	* `/src/interactivity/win32` – Implements the console host window, including its menus, clipboard, and window message handling.
	* `/src/propslib` – Reads and writes console settings in the registry and Windows shortcut files.
	* `/src/renderer` – Draws text from the buffer.
		* `/src/renderer/atlas` – Windows Terminal's [Atlas rendering engine](../src/renderer/atlas/README.md), with Direct2D and Direct3D backends.
		* `/src/renderer/base` – Determines which parts of the buffer to draw and passes drawing commands to the rendering engine.
		* `/src/renderer/gdi` – Draws text using the Windows Graphics Device Interface (GDI).
		* `/src/renderer/inc` – Interfaces shared by the rendering engines.
	* `/src/server` – Receives requests from the console driver and dispatches console API calls.
	* `/src/terminal` – Virtual terminal (VT) support.
		* `/src/terminal/adapter` – Applies VT commands to the terminal, for example by moving the cursor or changing text attributes.
		* `/src/terminal/parser` – Recognizes control sequences in a stream of characters and dispatches the corresponding commands.
	* `/src/tools` – Source code for utilities such as ColorTool and ConsoleBench.
	* `/src/tsf` – Integrates the console with the Windows Text Services Framework for input methods such as IMEs.
* `/tools` – Scripts for building, testing, and formatting the code. See the [tools guide](../tools/README.md).

MSBuild generates binaries in `/bin` and intermediate files in `/obj`. These directories may be absent in a fresh checkout.

## Host File Overview

Start in [src/host](../src/host/) for console behavior. For example, if selecting text works but copying it fails, check the selection code in `src/host` and the clipboard code in `src/interactivity/win32`.

| Area | Files relative to `src/host` |
| --- | --- |
| Startup and initialization | [exe/exemain.cpp](../src/host/exe/exemain.cpp), `init.cpp`, `srvinit.cpp` |
| Console state and settings | `consoleInformation.cpp`, `globals.cpp`, `settings.cpp`, `registry.cpp` |
| Console API calls and handles | `directio.cpp`, `getset.cpp`, `handle.cpp` |
| Keyboard input and input buffering | `input.cpp`, `inputBuffer.cpp`, `inputKeyInfo.cpp`, `inputReadHandleData.cpp` |
| Command-line editing and history | `cmdline.cpp`, `history.cpp`, `readDataCooked.cpp` |
| Output and stream processing | `output.cpp`, `_output.cpp`, `stream.cpp`, `_stream.cpp`, `outputStream.cpp` |
| Double-byte characters | `dbcs.cpp` |
| Screen buffer and rendering | `screenInfo.cpp`, `renderData.cpp` |
| Scrolling and text selection | `scrolling.cpp`, [selection.cpp](../src/host/selection.cpp), `selectionInput.cpp`, `selectionState.cpp` |
| Tracing | `tracing.cpp` |

Related code lives in two other directories.

* [src/interactivity/win32](../src/interactivity/win32/) handles the console window (`window.cpp`, `windowproc.cpp`, `windowdpiapi.cpp`), its icon (`icon.cpp`), the Find dialog (`find.cpp`), and [clipboard operations](../src/interactivity/win32/Clipboard.cpp).
* [src/buffer/out/cursor.cpp](../src/buffer/out/cursor.cpp) tracks the cursor position and appearance in the text buffer.
