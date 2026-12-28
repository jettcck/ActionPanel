param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$hostName = 'org.actionpanel.browser'
$manifest = Join-Path $PSScriptRoot "$hostName.json"
$exe = Join-Path (Split-Path -Parent $PSScriptRoot) 'ActionPanelBrowserHost.exe'
$roots = @('Software\Google\Chrome\NativeMessagingHosts','Software\Microsoft\Edge\NativeMessagingHosts')
if (!$Remove) {
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'ActionPanelBrowserHost.exe not found.' }
    $json = [ordered]@{
        name = $hostName
        description = 'ActionPanel browser search'
        path = $exe
        type = 'stdio'
        allowed_origins = @('chrome-extension://odkdbapimmjcmddkdkkfpidajefeebhl/')
    } | ConvertTo-Json
    [IO.File]::WriteAllText($manifest, $json, [Text.UTF8Encoding]::new($false))
}
foreach ($root in $roots) {
    $key = "$root\$hostName"
    if ($Remove) {
        if ([Microsoft.Win32.Registry]::GetValue("HKEY_CURRENT_USER\$key",'','') -eq $manifest) {
            [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($key,$false)
        }
    } else {
        [Microsoft.Win32.Registry]::SetValue("HKEY_CURRENT_USER\$key",'',$manifest)
    }
}
if ($Remove) {
    if (Test-Path -LiteralPath $manifest -PathType Leaf) { Remove-Item -LiteralPath $manifest }
    Write-Output 'Removed ActionPanel browser host registration for this copy.'
} else {
    Write-Output 'Load this unpacked extension in Chrome or Edge:'
    Write-Output (Join-Path $PSScriptRoot 'connector')
}
