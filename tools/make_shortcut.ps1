<#
.SYNOPSIS
  Make a shortcut (on the desktop, by default) that opens imterm straight into a program, such as an ImGui app on a Linux machine.

.DESCRIPTION
  The shortcut starts imterm.exe with the program as its first console (see `imterm.exe --help`): a double click on it opens imterm, which
  runs  ssh -t <user@host> <command>  and draws the app that command starts (an app built with imterm_remote, such as tools/imgui_demo).
  When the program ends well the window closes; when it ends with an error (ssh could not connect, say) the window stays, with what was
  said, until a key is pressed.

.EXAMPLE
  .\make_shortcut.ps1 -Name "Demo on Linux" -SshTarget me@linuxbox -Remote "~/source/imterm/tools/imgui_demo"

.EXAMPLE
  .\make_shortcut.ps1 -Name "Linux shell" -SshTarget me@linuxbox            # no command: the other machine's shell

.EXAMPLE
  .\make_shortcut.ps1 -Name "PowerShell 7" -CommandLine "pwsh.exe -NoLogo"  # any program on this PC
#>
param(
  [Parameter(Mandatory = $true)][string]$Name,        # the shortcut's name, and the window's title
  [string]$SshTarget,                                 # user@host (or a name from your ssh config)
  [string]$Remote,                                    # what to run there (empty: its shell)
  [int]$Port = 0,                                     # ssh port, if not 22
  [string]$Identity,                                  # the ssh key file to use, if not the default
  [string]$CommandLine,                               # instead of ssh: any program and arguments, as you would type them
  [string]$Folder = [Environment]::GetFolderPath('Desktop'),
  [string]$Imterm,                                    # imterm.exe (default: beside this script, or ..\build)
  [switch]$NoHold,                                    # close the window at once when the program fails
  [switch]$Print                                      # only show the command line; make no shortcut
)

$ErrorActionPreference = 'Stop'

if (-not $Imterm) {
  foreach ($candidate in @((Join-Path $PSScriptRoot 'imterm.exe'), (Join-Path $PSScriptRoot '..\build\imterm.exe'))) {
    if (Test-Path -LiteralPath $candidate) { $Imterm = (Resolve-Path -LiteralPath $candidate).Path; break }
  }
}
if (-not $Imterm -or -not (Test-Path -LiteralPath $Imterm)) { throw "imterm.exe not found: give its path with -Imterm" }
if (-not $SshTarget -and -not $CommandLine) { throw "give -SshTarget (user@host), or -CommandLine" }
if ($SshTarget -and $CommandLine) { throw "give -SshTarget or -CommandLine, not both" }

# One argument, quoted the way Windows programs read it back.
function Quote([string]$Text) {
  if ($Text -eq '') { return '""' }
  if ($Text -notmatch '[\s"]') { return $Text }
  return '"' + ($Text -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
}

$arguments = @()
if (-not $NoHold) { $arguments += '--hold' }
$arguments += '--title'
$arguments += (Quote $Name)
if ($SshTarget) {
  $arguments += 'ssh'
  $arguments += '-t'                                  # a terminal on the other side: an ImGui app needs one
  if ($Port -gt 0) { $arguments += '-p'; $arguments += "$Port" }
  if ($Identity) { $arguments += '-i'; $arguments += (Quote $Identity) }
  $arguments += (Quote $SshTarget)
  if ($Remote) { $arguments += (Quote $Remote) }
  if (-not (Get-Command ssh.exe -ErrorAction SilentlyContinue)) {
    Write-Warning "ssh.exe was not found on this PC (Settings > Apps > Optional features > OpenSSH Client): the shortcut will not work until it is there."
  }
} else {
  $arguments += $CommandLine
}
$line = $arguments -join ' '

if ($Print) {
  Write-Output "`"$Imterm`" $line"
  return
}

$path = Join-Path $Folder ($Name + '.lnk')
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut($path)
$link.TargetPath = $Imterm
$link.Arguments = $line
$link.WorkingDirectory = [Environment]::GetFolderPath('UserProfile')
$link.IconLocation = "$Imterm,0"
$link.Description = $Name
$link.Save()
Write-Output "made $path"
Write-Output "  runs: `"$Imterm`" $line"
