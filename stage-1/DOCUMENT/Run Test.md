##### phase 1
```powershell
vào folder: hugo-db
powershell : mingw32-make test
```

##### phase 2
```powershell
vào folder: hugo-db
chcp 65001       # 1 lần cho session, để hiển thị tiếng Việt
mingw32-make test
```

##### phase 2b
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test       # tất cả 4 test
mingw32-make test2b     # chỉ disk B-tree
```

##### phase 3
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test       # tất cả 5 phase test
mingw32-make test3      # chỉ buffer pool
```

##### phase 4
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test          # tất cả 6 phase
mingw32-make test4         # chỉ WAL functional
mingw32-make crash4        # crash test 200 iterations
```

##### phase 5
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test
```

##### phase 6 
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test
```

##### phase 7
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test         
mingw32-make cli           
./hugo.exe
```


##### phase 8
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test          # pass tất cả incl. test8 + test8exec
mingw32-make cli_disk      # build hugo_disk.exe
./hugo_disk.exe mydb.hugo  # persistence thực sự
```

##### phase 8b 
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make test           # 13 targets, tất cả pass
mingw32-make cli_disk       # build hugo_disk.exe
./hugo_disk.exe mydb.hugo   # WAL tự động, recovery tự động
```

##### final phase
```powershell
vào folder: hugo-db
chcp 65001
mingw32-make serve
mingw32-make cli_disk
./hugo_serve.exe mydb.hugo 7777
```


