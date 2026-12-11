# worktree-setup: makes a fresh MModule worktree buildable, offline.
#   pwsh -NoProfile -File .claude\skills\worktree-setup\setup.ps1 [-Worktree <dir>] [-SkipConfigure]
#
# 1. Checks out every submodule of .gitmodules, and theirs in turn (dsp56300's asmjit, freetype's dlg), from a
#    repository already on this disk that holds the commit its parent pins: the main checkout's .git/modules, or else
#    a worktree's .git/worktrees/<name>/modules (source/JUCE9 lives only there, and so does a submodule commit made in
#    a worktree). The URLs are given on the command line, never written to any config, so `git submodule status`
#    shows `-` afterwards: that is expected.
# 2. Configures temp/cmake_vs22 as CLAUDE.md's Build section says, unless it is configured already or -SkipConfigure.
#    The gate configures temp/cmake_lockstep itself the first time it runs.
# Exit 0 when done, 1 with the reason when a submodule has no local repository holding its commit or a step fails.
param(
    [string]$Worktree = (Get-Location).Path,
    [switch]$SkipConfigure
)
$ErrorActionPreference = 'Stop'
Set-Location $Worktree

$common = (git rev-parse --path-format=absolute --git-common-dir).Trim()
if($LASTEXITCODE -ne 0) { Write-Output "not a git worktree: $Worktree"; exit 1 }

# Where submodule repositories live: the main checkout's modules first, then each worktree's
$roots = @(Join-Path $common 'modules') + @(Get-ChildItem (Join-Path $common 'worktrees') -Directory -ErrorAction SilentlyContinue |
    ForEach-Object { Join-Path $_.FullName 'modules' })

# Checks out the submodules of the checkout in $_dir, whose repositories sit under $_roots (one modules folder per
# copy of this checkout's repository), then theirs. Returns false on a failure, having said why
function Initialize-Submodules([string]$_dir, [string[]]$_roots)
{
    if(-not (Test-Path (Join-Path $_dir '.gitmodules'))) { return $true }
    $subs = git -C $_dir config -f .gitmodules --get-regexp '^submodule\..*\.path$' | ForEach-Object {
        $key, $path = $_ -split ' ', 2
        [pscustomobject]@{ Name = $key -replace '^submodule\.(.*)\.path$', '$1'; Path = $path }
    }
    # core.longpaths: JUCE's iOS example assets pass Windows' 260 characters under a deep worktree
    $config = @('-c', 'protocol.file.allow=always', '-c', 'core.longpaths=true')
    $found = @()
    foreach($s in $subs)
    {
        # The commit the parent pins, and the first local repository that holds it
        $pinned = ((git -C $_dir ls-tree HEAD -- $s.Path) -split '\s+')[2]
        $repos = $_roots | ForEach-Object { Join-Path $_ $s.Name } | Where-Object { Test-Path (Join-Path $_ 'HEAD') }
        $repo = $repos | Where-Object {
            git --git-dir $_ cat-file -e "$pinned^{commit}" 2>$null; $LASTEXITCODE -eq 0
        } | Select-Object -First 1
        if(-not $repo)
        {
            Write-Host ("no local repository holds {0} at {1} (fetch it in the main checkout)" -f $s.Name,
                $pinned.Substring(0, 8))
            return $false
        }
        $config += @('-c', ("submodule.{0}.url={1}" -f $s.Name, ($repo -replace '\\', '/')))
        $found += [pscustomobject]@{ Path = $s.Path; Repos = $repos }
        Write-Host ("{0,-40} from {1}" -f (Join-Path $_dir $s.Path).Substring($Worktree.Length + 1), $repo)
    }
    git -C $_dir @config submodule update --init -- @($subs.Path) | Out-Host
    if($LASTEXITCODE -ne 0) { Write-Host "submodule update failed in $_dir"; return $false }
    foreach($f in $found)
    {
        # Its own submodules' repositories: the modules folder of each copy of its repository
        $inner = $f.Repos | ForEach-Object { Join-Path $_ 'modules' } | Where-Object { Test-Path $_ }
        if(-not (Initialize-Submodules (Join-Path $_dir $f.Path) $inner)) { return $false }
    }
    return $true
}

if(-not (Initialize-Submodules $Worktree $roots)) { exit 1 }

if($SkipConfigure) { exit 0 }
if(Test-Path 'temp\cmake_vs22\CMakeCache.txt') { Write-Output "temp\cmake_vs22 already configured"; exit 0 }
cmake . -B temp/cmake_vs22 -G "Visual Studio 17 2022" -DBUILD_TESTING=ON `
    -Dgearmulator_BUILD_JUCEPLUGIN_AU=OFF -Dgearmulator_BUILD_JUCEPLUGIN_CLAP=OFF -Dgearmulator_BUILD_JUCEPLUGIN_LV2=OFF `
    -Dgearmulator_BUILD_JUCEPLUGIN_Standalone=OFF -Dgearmulator_BUILD_JUCEPLUGIN_VST2=OFF -Dgearmulator_BUILD_FX_PLUGIN=OFF
if($LASTEXITCODE -ne 0) { Write-Output "cmake configure failed"; exit 1 }
Write-Output "ready: build with cmake --build temp/cmake_vs22 --config Release -j 6 --target <target>"
