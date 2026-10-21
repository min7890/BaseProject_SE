param(
    [ValidateRange(1024, 65535)]
    [int]$Port = 8765
)

$monitorConfiguredPort = 0
if (-not $PSBoundParameters.ContainsKey('Port') -and
    [int]::TryParse($env:RPG_MONITOR_PORT, [ref]$monitorConfiguredPort) -and
    $monitorConfiguredPort -ge 1024 -and $monitorConfiguredPort -le 65535)
{
    $Port = $monitorConfiguredPort
}

$monitorUrl = "http://127.0.0.1:$Port/"
$monitorBrowserCandidates = @()
foreach ($monitorProgramDirectory in @(${env:ProgramFiles(x86)}, $env:ProgramFiles))
{
    if ($monitorProgramDirectory)
    {
        $monitorBrowserCandidates += Join-Path $monitorProgramDirectory 'Microsoft\Edge\Application\msedge.exe'
        $monitorBrowserCandidates += Join-Path $monitorProgramDirectory 'Google\Chrome\Application\chrome.exe'
    }
}
$monitorBrowser = $monitorBrowserCandidates |
    Where-Object { Test-Path -LiteralPath $_ } |
    Select-Object -First 1

if ($monitorBrowser)
{
    Start-Process -FilePath $monitorBrowser -ArgumentList @('--new-window', $monitorUrl)
}
else
{
    Start-Process $monitorUrl
    Write-Host '페이지의 새 창으로 열기 버튼으로 별도 창을 열 수 있습니다.'
}
