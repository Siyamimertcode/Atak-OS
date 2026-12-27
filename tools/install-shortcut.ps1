# Create an entry point for this checkout without copying the guest disk.
$ErrorActionPreference = 'Stop'
$packaged = Test-Path -LiteralPath (Join-Path $PSScriptRoot 'firmware') -PathType Container
$project = if ($packaged) { $PSScriptRoot } else { (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path }
$python = (Get-Command pythonw.exe -CommandType Application | Select-Object -First 1).Source
$viewer = if ($packaged) { Join-Path $project 'launch_windows.pyw' } else { Join-Path $project 'tools\view.pyw' }
$name = if ($packaged) { 'Atak OS A2 - UEFI Preview 4.lnk' } else { 'Atak OS A2.lnk' }
$icon = Join-Path $project 'assets\atak-a2.ico'
$path = Join-Path ([Environment]::GetFolderPath('DesktopDirectory')) $name
if (!(Test-Path -LiteralPath $viewer) -or !(Test-Path -LiteralPath $icon)) {
    throw 'Atak OS A2 files are missing.'
}
$arguments = '"' + $viewer + '"'
$link = (New-Object -ComObject WScript.Shell).CreateShortcut($path)
if ((Test-Path -LiteralPath $path) -and ($link.Arguments -ne $arguments -or $link.TargetPath -ne $python)) {
    throw 'An unrelated shortcut with this name already exists.'
}
$link.TargetPath = $python
$link.Arguments = $arguments
$link.WorkingDirectory = $project
$link.IconLocation = "$icon,0"
$link.Description = 'Atak OS A2 | x86_64'
$link.Save()
Get-Item -LiteralPath $path
