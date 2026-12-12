# Explorer caches thumbnails keyed by the FILE (id + modified time), not by our database.
# If a badge does not update after a status change, run this to flush the cache (restarts Explorer).
Stop-Process -Name explorer -Force
Start-Sleep 1
Remove-Item "$env:LOCALAPPDATA\Microsoft\Windows\Explorer\thumbcache_*.db" -Force -ErrorAction SilentlyContinue
Start-Process explorer.exe
