# Checks the window of cs2-private-server on a real, disposable Windows (GitHub's windows-latest), with its own
# Windows PowerShell 5.1, cmd.exe and Edge. A small stand-in takes the place of cs2.exe. Not part of the kit.
#   powershell -NoProfile -ExecutionPolicy Bypass -File window-check.ps1 -Zip cs2-private-server-1.6.0.zip
# It sets HKCU\Software\Valve\Steam and ends cs2.exe, so never run it on a PC that has Steam.
param([Parameter(Mandatory = $true)][string]$Zip, [string]$Fake = '')
$ErrorActionPreference = 'Stop'
if (Test-Path 'HKCU:\Software\Valve\Steam') { throw 'This PC has Steam. Run this only on a disposable machine.' }
$Zip = (Resolve-Path $Zip).ProviderPath
# Not $env:TEMP, which can be the short form with RUNNER~1 in it: the firewall takes no rule for that.
$T = Join-Path $env:LOCALAPPDATA 'Temp\window check (1)'; $n = 0; $bad = 0
New-Item -ItemType Directory -Force $T | Out-Null
function Is($ok, [string]$what, $more = '') { $script:n++; if ($ok) { "ok    $what" } else { $script:bad++; "FAIL  $what  $more" } }
$env:LOCALAPPDATA = Join-Path $T 'local'; $D = Join-Path $env:LOCALAPPDATA 'cs2-private-server'
New-Item -ItemType Directory -Force $D | Out-Null
Set-Content (Join-Path $D 'no-auto-update.txt') 'off'
Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory($Zip, $T); $Kit = Join-Path $T 'cs2-private-server'
$steam = Join-Path $T 'Steam'; $g = "$steam\steamapps\common\Counter-Strike Global Offensive\game"
foreach ($x in "$g\bin\win64", "$g\csgo\cfg", "$g\csgo\maps") { New-Item -ItemType Directory -Force $x | Out-Null }
Set-Content "$steam\steamapps\appmanifest_730.acf" "`"AppState`"`n{`n`t`"installdir`"`t`t`"Counter-Strike Global Offensive`"`n`t`"StateFlags`"`t`t`"4`"`n}"
Set-Content "$g\csgo\steam.inf" "ClientVersion=2000955`nPatchVersion=1.42.0.2"
foreach ($m in 'de_nuke', 'de_inferno', 'de_mirage', 'cs_office', 'ar_shoots', 'de_nuke_vanity') { Set-Content "$g\csgo\maps\$m.vpk" 'x' }
New-Item -Force 'HKCU:\Software\Valve\Steam' | Out-Null
New-ItemProperty -Force 'HKCU:\Software\Valve\Steam' -Name SteamPath -Value ($steam -replace '\\', '/') | Out-Null
if ($Fake) { Copy-Item $Fake "$g\bin\win64\cs2.exe" } else {
    Add-Type -OutputAssembly "$g\bin\win64\cs2.exe" -OutputType ConsoleApplication -TypeDefinition @"
using System; using System.IO; using System.Net; using System.Net.Sockets; using System.Text; using System.Text.RegularExpressions;
class P { static void Log(string s) { File.AppendAllText(@"told.txt", s + "\n"); }
 static void Put(Stream s, int i, int k, string t) { var b = Encoding.UTF8.GetBytes(t); var w = new BinaryWriter(s); w.Write(b.Length + 10); w.Write(i); w.Write(k); w.Write(b); w.Write((short)0); w.Flush(); }
 static int Main(string[] a) { File.WriteAllText("told.txt", "ARGS " + string.Join(" ", a) + "\n"); System.Threading.Thread.Sleep(2000);
  var pw = Regex.Match(File.ReadAllText(@"..\..\csgo\cfg\cs2private\window.cfg"), "rcon_password \"(\\w+)\"").Groups[1].Value;
  var l = new TcpListener(IPAddress.Loopback, 27015); l.Start();
  while (true) { var c = l.AcceptTcpClient(); try { var s = c.GetStream(); var r = new BinaryReader(s); bool ok = false;
    while (true) { int n = r.ReadInt32(); var b = r.ReadBytes(n); int i = BitConverter.ToInt32(b, 0), k = BitConverter.ToInt32(b, 4); var t = Encoding.UTF8.GetString(b, 8, n - 10);
     if (k == 3) { ok = pw != "" && t == pw; Put(s, 0, 0, ""); Put(s, ok ? i : -1, 2, ""); }
     else if (ok) { Log(t); if (t == "quit") return 0; Put(s, i, 0, t == "status" ? "players  : 1 humans, 0 bots (20 max)\n" : ""); } } } catch { } c.Close(); } } }
"@ }
$told = "$g\bin\win64\told.txt"; if ($Fake) { $told = 'C:\out.txt', 'C:\told.txt' }
function Told { $r = ''; foreach ($f in $told) { if (Test-Path $f) { $r += [IO.File]::ReadAllText($f) -replace "`r" } }; $r }
function Wait-For([scriptblock]$test, [int]$seconds = 30) { $e = (Get-Date).AddSeconds($seconds); while ((Get-Date) -lt $e) { if (& $test) { return $true }; Start-Sleep -Milliseconds 300 }; $false }
function Post([string]$name, $body = @{}, [string]$key = '') {
    (Invoke-WebRequest -UseBasicParsing -Method Post -Uri "$script:At/api/$name" -ContentType 'application/json' -Headers @{ 'X-Key' = $key } -Body (ConvertTo-Json -Compress $body)).Content | ConvertFrom-Json
}
function State { $script:Now = Post 'state' @{} $script:Key; $script:Now.state }

function Network([string]$who) { @(& "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "$Kit\network.ps1" $who "$g\bin\win64\cs2.exe") }
"Windows PowerShell $($PSVersionTable.PSVersion), $([Environment]::OSVersion.VersionString)"
# As a double-click does it. Its answer 0 means that a browser really opened the page and used the one-time key.
$p = Start-Process -FilePath "$env:SystemRoot\System32\cmd.exe" -ArgumentList '/d', '/s', '/c', "`"`"$Kit\start-server.cmd`" < nul > `"$T\start.txt`" 2>&1`"" -PassThru -WindowStyle Hidden
$h = $p.Handle
$done = $p.WaitForExit(60000)
Is ($done -and $p.ExitCode -eq 0 -and (Test-Path "$D\window-open.txt")) 'start-server.cmd opens the window in a browser' (Get-Content "$T\start.txt" | Out-String)
Is (Test-Path "$D\window.json") 'the program behind the window runs'
$note = Get-Content "$D\window.json" | Out-String | ConvertFrom-Json; $At = "http://127.0.0.1:$($note.port)"
$page = Invoke-WebRequest -UseBasicParsing "$At/"
Is ($page.StatusCode -eq 200 -and $page.Content -match 'CS2 private server' -and $page.Content -cnotmatch 'NONCE') 'the page'
$ticket = (Post 'again' @{ secret = $note.secret }).ticket; $Key = (Post 'open' @{ ticket = $ticket }).key
$refused = $false; try { [void](Post 'open' @{ ticket = $ticket }) } catch { $refused = $true }; Is $refused 'a key works once'
$refused = $false; try { [void](Post 'state' @{} 'x') } catch { $refused = $true }; Is $refused 'no answer without the key'
Is (Wait-For { (State) -eq 'idle' }) 'finds the CS2' ($Now | ConvertTo-Json -Compress)
Is ($Now.ready -and ($Now.maps.competitive -join ' ') -eq 'de_inferno de_mirage de_nuke cs_office' -and ($Now.maps.armsrace -join ' ') -eq 'ar_shoots') 'lists the maps' ($Now | ConvertTo-Json -Compress)
[void](Post 'start' @{ who = 'solo'; mode = 'casual'; map = 'de_nuke'; bots = $false } $Key)
Is (Wait-For { (State) -eq 'running' -and $Now.remote }) 'starts the server and reaches it' ($Now | ConvertTo-Json -Compress)
Is ((Told) -match '-dedicated -insecure -usercon -port 27015 -ip 127\.0\.0\.1 .*bots_off\.cfg .*rules_casual\.cfg \+map de_nuke') 'with the right words' (Told)
Is ($Now.people -ge 1 -and $Now.join -eq '127.0.0.1:27015' -and $Now.password.Length -ge 8) 'people, address and password' ($Now | ConvertTo-Json -Compress)
$rules = [IO.File]::ReadAllText("$g\csgo\cfg\cs2private\rules_casual.cfg"); Is ($rules -match "cs2private_bots`r`nexec cs2private/window.cfg\s*$") 'rules end with bots and the window' $rules
[void](Post 'change' @{ mode = 'wingman'; map = 'de_inferno'; bots = $true } $Key); Is ((Told) -match "exec cs2private/bots_on.cfg\nexec cs2private/mode_wingman.cfg\nchangelevel de_inferno") 'changes mode, map and bots' (Told)
[void](Post 'shots' @{ on = $false } $Key); [void](State); Is ((Told) -match 'cs2vr_shots off' -and $Now.shots -eq $false) 'shots from the gun off while it runs' (Told)
[void](Post 'command' @{ text = 'cs2vr_test hands' } $Key); Is ((Told) -match 'cs2vr_test hands') 'a command' (Told)
[void](Post 'stop' @{} $Key); Is (Wait-For { (State) -eq 'idle' }) 'stops it'; Is ((Told) -match "quit\n" -and -not (Get-Process cs2 -ErrorAction SilentlyContinue)) 'by quit' (Told)
[void](Post 'start' @{ who = 'solo'; mode = 'casual'; map = 'de_nuke'; bots = $true; shots = $false } $Key); [void](Wait-For { Get-Process cs2 -ErrorAction SilentlyContinue })
Is (Wait-For { (Told) -match '-dedicated -insecure -cs2vr_noshots -usercon' }) 'shots from the gun off, as a word at the start' (Told); [void](Post 'stop' @{} $Key)
Is ((Wait-For { (State) -eq 'idle' }) -and -not (Get-Process cs2 -ErrorAction SilentlyContinue)) 'stops one that is still starting'
# Windows' own answers about the network and its firewall, here for a made-up cs2.exe
if (Get-Command New-NetFirewallRule -ErrorAction SilentlyContinue) { try {
    $clock = [Diagnostics.Stopwatch]::StartNew(); $a = Network 'lan'; "network.ps1 took $([int]$clock.Elapsed.TotalSeconds) seconds:"; $a
    Is (@($a | Where-Object { $_ -match '^address \d+\.\d+\.\d+\.\d+$' }).Count -eq 1 -and -not @($a | Where-Object { $_ -notmatch '^(address|NOTE:) ' })) 'finds the address on the network' ($a -join ' | ')
    $rule = @{ Program = "$g\bin\win64\cs2.exe"; Direction = 'Inbound'; Action = 'Block'; DisplayName = 'window check'; Profile = 'Any' }
    [void](New-NetFirewallRule @rule); $a = Network 'lan'; Is (@($a | Where-Object { $_ -like 'NOTE: Windows Firewall blocks this server*' }).Count -eq 1) 'sees that the firewall blocks it' ($a -join ' | ')
    $a = Network 'friends'; Is (@($a).Count -eq 1 -and "$a" -like 'NOTE: Windows Firewall blocks*') 'also for friends elsewhere' ($a -join ' | ')
} catch { Is $false 'the network checks' "$_ $($_.FullyQualifiedErrorId) $($_.ScriptStackTrace)" } finally { Remove-NetFirewallRule -DisplayName 'window check' -ErrorAction SilentlyContinue } } else { 'skipped: the network checks, 3' }
Is ($Now.last.map -eq 'de_nuke' -and (Test-Path "$D\last-choices.json")) 'keeps the last choices' ($Now | ConvertTo-Json -Compress)
[void](Post 'password' @{} $Key); Is (-not (Test-Path "$D\password.txt") -and (State) -eq 'idle' -and -not $Now.saved) 'forgets the password when asked'
Is ($Now.log.Count -gt 0) 'messages' ; ($Now.log -join "`n")
"$($n - $bad) of $n"
Get-Process cs2, msedge -ErrorAction SilentlyContinue | Stop-Process -Force
Remove-Item -Recurse 'HKCU:\Software\Valve'
exit $bad
