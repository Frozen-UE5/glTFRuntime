[CmdletBinding()]
param([Parameter(Mandatory)][string]$EngineRoot,[Parameter(Mandatory)][string]$ProjectRoot)

$ErrorActionPreference = 'Stop'
$engine = (Resolve-Path -LiteralPath $EngineRoot).Path
$project = (Resolve-Path -LiteralPath $ProjectRoot).Path
$installed = Join-Path $engine 'Engine\Plugins\GaussianSplat'
$plugins = Join-Path $project 'Plugins'
$dest = Join-Path $plugins 'GaussianSplat'
$relativeHeader = 'Source\GaussianSplat\Internal\GaussianSplat.h'
$srcHeader = Join-Path $installed $relativeHeader
$text = [IO.File]::ReadAllText($srcHeader)
$anchor = 'FSharedStruct RuntimeDataStruct;'
if ([regex]::Matches($text, [regex]::Escape($anchor)).Count -ne 1) { throw "The installed GaussianSplat.h does not match the UE5.9 runtime layout." }
if (-not (Get-ChildItem -LiteralPath $project -File -Filter '*.uproject')) { throw 'ProjectRoot must contain a .uproject file.' }
if (Test-Path -LiteralPath $dest) {
	$bridgeMatches = $true
	foreach ($relative in @('Source\GaussianSplat\Public\GaussianSplatRuntimeImport.h','Source\GaussianSplat\Private\GaussianSplatRuntimeImport.cpp')) {
		$existing = Join-Path $dest $relative
		if (-not (Test-Path -LiteralPath $existing) -or (Get-FileHash -LiteralPath $existing).Hash -ne (Get-FileHash -LiteralPath (Join-Path $PSScriptRoot $relative)).Hash) { $bridgeMatches = $false }
	}
	$header = Join-Path $dest $relativeHeader
	$rulesFile = Join-Path $dest 'Source\GaussianSplatSceneViewExtension\GaussianSplatSceneViewExtension.Build.cs'
	if ($bridgeMatches -and (Test-Path -LiteralPath $header) -and [IO.File]::ReadAllText($header).Contains('friend struct FGaussianSplatRuntimeAssetFactory;') -and
		(Test-Path -LiteralPath $rulesFile) -and [IO.File]::ReadAllText($rulesFile).Contains('Source/Runtime/Renderer/Internal')) { Write-Output $dest; return }
	throw "A different project-local GaussianSplat plugin already exists at $dest. Merge the bridge as described in README.md."
}
New-Item -ItemType Directory -Force -Path $plugins | Out-Null
$temp = Join-Path $plugins ('.GaussianSplat-' + [Guid]::NewGuid().ToString('N'))
try {
	New-Item -ItemType Directory -Path $temp | Out-Null
	foreach ($item in @('GaussianSplat.uplugin','Source','Shaders','Content','Config','Niagara')) {
		$from = Join-Path $installed $item
		if (Test-Path -LiteralPath $from) { Copy-Item -LiteralPath $from -Destination $temp -Recurse }
	}
	$module = Join-Path $temp 'Source\GaussianSplat'
	New-Item -ItemType Directory -Path (Join-Path $module 'Public') -Force | Out-Null
	foreach ($relative in @('Public\GaussianSplatRuntimeImport.h','Private\GaussianSplatRuntimeImport.cpp')) {
		Copy-Item -LiteralPath (Join-Path "$PSScriptRoot\Source\GaussianSplat" $relative) -Destination (Join-Path $module $relative)
	}
	[IO.File]::WriteAllText((Join-Path $temp $relativeHeader), $text.Replace($anchor, "friend struct FGaussianSplatRuntimeAssetFactory;`r`n`t$anchor"))
	$rulesPath = Join-Path $temp 'Source\GaussianSplatSceneViewExtension\GaussianSplatSceneViewExtension.Build.cs'
	$rules = [IO.File]::ReadAllText($rulesPath)
	$ruleAnchor = 'PrivateIncludePaths.Add(System.IO.Path.Combine(EngineDirectory, "Source/Runtime/Renderer/Private"));'
	if (-not $rules.Contains($ruleAnchor)) { throw 'Unexpected GaussianSplatSceneViewExtension build rules.' }
	[IO.File]::WriteAllText($rulesPath, $rules.Replace($ruleAnchor, $ruleAnchor + [Environment]::NewLine + $ruleAnchor.Replace('/Private', '/Internal')))
	if ([IO.Path]::GetDirectoryName((Resolve-Path -LiteralPath $temp).Path) -ne $plugins -or [IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($dest)) -ne $plugins) { throw 'Unexpected project plugin paths.' }
	Move-Item -LiteralPath $temp -Destination $dest
	Write-Output $dest
} finally {
	if (Test-Path -LiteralPath $temp) {
		$resolved = (Resolve-Path -LiteralPath $temp).Path
		if ([IO.Path]::GetDirectoryName($resolved) -eq $plugins -and [IO.Path]::GetFileName($resolved).StartsWith('.GaussianSplat-')) {
			Remove-Item -LiteralPath $resolved -Recurse -Force
		}
	}
}