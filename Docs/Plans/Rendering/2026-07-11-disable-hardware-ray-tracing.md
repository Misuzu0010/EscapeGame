# Disable Hardware Ray Tracing Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (- [ ]) syntax for tracking.

**Goal:** Disable EscapeGame's hardware ray tracing while retaining Lumen software mesh-distance-field tracing, then verify that the editor loads the default map without an immediate GPU crash.

**Architecture:** The change is limited to four renderer CVars in DefaultEngine.ini. DX12 and SM6 remain enabled so the test isolates hardware ray tracing instead of replacing the entire RHI. Verification first checks the persisted configuration, then starts the editor and inspects its newly written log.

**Tech Stack:** Unreal Engine 5.7.4, D3D12, Lumen, Windows PowerShell diagnostics.

---

### Task 1: Apply and Verify the Renderer Configuration

**Files:**
- Modify: D:/unreal project/EscapeGame/Config/DefaultEngine.ini:10-25
- Test: PowerShell assertion over the four renderer CVars

- [ ] **Step 1: Run the configuration assertion before editing**

Run:

~~~powershell
$p = 'D:\unreal project\EscapeGame\Config\DefaultEngine.ini'
$expected = @(
  'r.RayTracing=False',
  'r.RayTracing.RayTracingProxies.ProjectEnabled=False',
  'r.RayTracing.Shadows=False',
  'r.Lumen.TraceMeshSDFs=1'
)
$content = Get-Content -LiteralPath $p
$missing = $expected | Where-Object { $content -notcontains $_ }
if ($missing) { throw "Missing expected renderer settings: $($missing -join ', ')" }
~~~

Expected: FAIL because hardware ray tracing is currently enabled and software mesh-distance-field tracing is disabled.

- [ ] **Step 2: Change only the four renderer CVars**

Set the existing settings in D:/unreal project/EscapeGame/Config/DefaultEngine.ini to:

~~~ini
r.Lumen.TraceMeshSDFs=1
r.RayTracing=False
r.RayTracing.RayTracingProxies.ProjectEnabled=False
r.RayTracing.Shadows=False
~~~

- [ ] **Step 3: Re-run the configuration assertion**

Run the command from Step 1 unchanged.

Expected: PASS with no output.

- [ ] **Step 4: Commit the isolated configuration change**

Run:

~~~powershell
git -C 'D:\unreal project\EscapeGame' add -- Config/DefaultEngine.ini
git -C 'D:\unreal project\EscapeGame' commit -m "fix: disable hardware ray tracing fallback"
~~~

Expected: A commit containing only Config/DefaultEngine.ini.

### Task 2: Verify the Default Editor Startup Path

**Files:**
- Inspect: D:/unreal project/EscapeGame/Saved/Logs/EscapeGame.log
- Inspect: D:/unreal project/EscapeGame/Saved/Logs/D3D12.*.nv-gpudmp

- [ ] **Step 1: Check whether an editor instance is already active**

Run:

~~~powershell
Get-Process -Name UnrealEditor -ErrorAction SilentlyContinue |
  Select-Object Id, StartTime, MainWindowTitle
~~~

Expected: No output. If an editor is active, do not terminate it; ask the user to close it before launching the test.

- [ ] **Step 2: Record the current log modification time**

Run:

~~~powershell
Get-Item -LiteralPath 'D:\unreal project\EscapeGame\Saved\Logs\EscapeGame.log' |
  Select-Object LastWriteTime, Length
~~~

Expected: A timestamp and file length, used to distinguish the next editor run.

- [ ] **Step 3: Launch the project in Unreal Editor**

Run:

~~~powershell
Start-Process -FilePath 'E:\SoftWare\UE_Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe' `
  -ArgumentList '"D:\unreal project\EscapeGame\EscapeGame.uproject" -log' `
  -PassThru
~~~

Expected: Unreal Editor starts and loads the Demonstration startup map. The launch process remains active after at least 60 seconds.

- [ ] **Step 4: Inspect the fresh log for effective settings and GPU failure**

Run:

~~~powershell
$p = 'D:\unreal project\EscapeGame\Saved\Logs\EscapeGame.log'
Select-String -LiteralPath $p -Pattern 'r.RayTracing:0|r.Lumen.TraceMeshSDFs:1|GPU crash detected|DXGI_ERROR_DEVICE_HUNG|PageFault' -CaseSensitive:$false |
  ForEach-Object { '{0}: {1}' -f $_.LineNumber, $_.Line }
~~~

Expected: the effective CVar lines show ray tracing disabled and software tracing enabled; no GPU crash, device-hung, or page-fault line is present for this editor run.

- [ ] **Step 5: Report the result without overclaiming**

Expected: A stable first startup supports the hardware-ray-tracing hypothesis. A new crash requires retaining the new dump and comparing its shader type and breadcrumbs with the prior RayTracing Internal / RayTracing ClosestHit reports.
