# Mythical-AI-1.2
Mythical AI is Infosoft's flagship artificial intelligence platform, built for powerful reasoning, coding, creativity, and everyday tasks. With a growing family of specialised models, Mythical AI gives you the right intelligence for whatever you're building.

## Connect to roblox studio 

To connect Mythical AI to roblox studio, you need to install Mythical AI:
Before you install Mythical AI, install Mythical AI Command MCP CLI to run the commands

> go to: Plugins -> CLI -> Add Custom Command.
> Take language: Myth32
> run the following command:
> ``` roblox-/mcp/mcp.bat ```
> Create inside the Custom command a dir
> name the dir: Roblox
> check connections
> Done

## Connect multiple models

Our flagship Model does not include **any token or credits system**. The AI models(like Xire or Freyku or Mythical itself), are opensource models made by Infosoft's AI Technology* Neurasoft. To find and use multi-chat, connect Xire and Freyku to a Roblox folder:

Steps to connect multi-chat:

> Go to ``` Models ```
> after that, go to Usage -> Multi-chat
> Enable Multi-chat
> A error showing: ``` Usages will exeed normal amount, click i agree to continue, lags and delays will be much more common ```
> Agree the error
> after that, check connections
> if false, then go to Mythical Terminal
> run: ``` connect./mul-chat.bat ```
> you should see: Connected or not connected
> if not, then restart your computer, and try again

if you need the modular version, run this in the terminal:

``` start./mul-chat ${models-/model_name, model_name} ```

## Connect Freyku to other MCPs

Mythical is made for roblox devs, for connecting roblox studio, but to connect on other mcps, you need to change mcp app to all:

> Add a Model
> find the model what you use(eg. Freyku or Xire)
> Press settings on the Model
> and enable: ``` allow all MCP Apps ```
> after that go to mcp
> and connect the app
> check the connection

## Use a local model without an API key

Install and start [Ollama](https://ollama.com/download), then open Mythical
AI's Settings and download the recommended `qwen3:8b` model. Select **Local
(Ollama)** in the model menu and choose an installed model. Prompts are sent
only to Ollama at `127.0.0.1:11434`; this local route does not need a cloud
API key or use the Claude fallback. The recommended model download is several
gigabytes and is not included in the installer.

If Ollama is not running or the selected model is missing, Mythical shows a
setup/error message instead of returning a fabricated answer. Local models
can still make mistakes and require enough system memory to run. Local chat
does not itself operate Roblox Studio; use an MCP client with the connected
Studio tools for live project changes.

## Use the Mythical Roblox MCP server

The Windows build includes `roblox_mcp.exe`, a stdio MCP server. Configure your
MCP-compatible host to launch
`roblox\mcp\mcp.bat --stdio` (via `cmd.exe /c`) while Mythical AI is running.
Without `--stdio`, the batch file retains its existing Roblox Studio watchdog
behavior.
When the server starts, it launches the official Roblox Studio MCP server from
`%LOCALAPPDATA%\Roblox\mcp.bat` and makes its tools available alongside:

- `ask_mythical` for Roblox Studio, Luau, and general development questions
  (select `roblox`, `xire`, `freyku`, or local `ollama`).
- `mythical_status` to inspect the local bridge and model availability.
- `roblox_studio_status` to verify which Studio instances are connected.

The native Studio tools support inspecting and editing scripts, changing the
place, running Luau, and testing. Open Roblox Studio, enable **Assistant >
Manage MCP Servers > Enable Studio as MCP server**, and keep Studio open. The
in-app bridge checks Studio connection-status questions directly through the
bundled Roblox MCP client, independent of the selected model or cloud provider
quota. Explicit edit/run requests route through a restricted OpenCode agent
and still require OpenCode to be installed and Roblox Studio MCP enabled.
Ordinary chat does not receive Studio tools. Local Ollama prompts remain local;
Ollama does not get general Studio editing tools, while connection checks are
handled locally by the bridge. Only trust MCP clients you intend to give
access to your Studio projects. Edit/run requests use a selected Studio
instance and report only verified tool results.
`ask_mythical` forwards prompts to Mythical's local bridge at
`http://127.0.0.1:17841`; explicit Studio requests are routed to the scoped
Studio tools, connection-status checks query the live Studio list directly,
and other requests use the selected text model.

## Connect Claude to Mythical

Inorder to have a mult-ai-chat, open Mythical AI Command MCP CLI, and run the following commands:

``` system.-/mcp ${allow-all}* bat ```

and a option should appear saying: Run Command CLI, and press enter
Thats it!

## Rights:

All Models are powered by Claud
