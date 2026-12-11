# Kingdoms of Ember

Game hành động top-down bằng C++17, Raylib 5.5 và CMake. Hiện tại có thể chơi một lượt từ Town qua Ruins, Fortress, Kingdom, rồi mở khóa 25 tầng Tower of Trials sau boss cuối. Bản đồ, chỉ số và tỉ lệ loot đọc từ [`data/game_balance.json`](data/game_balance.json).

## Chạy game

Từ PowerShell tại thư mục dự án:

```powershell
.\build\PixelGame.exe
```

Khi chạy từ thư mục dự án, game đọc `data/game_balance.json` và tự lưu tiến trình vào `save.json`. Màn hình đầu có **New Game**, **Continue**, **Login** và **Register**. New Game mở bước chọn class (**1 Knight**, **2 Lancer**, **3 Tanker**); Continue khôi phục lượt đã lưu. New Game và Continue vẫn hoạt động offline. Login/Register gọi backend để xác thực; khi đăng nhập, game tải save trên server, tự đưa save local lên tài khoản nếu tài khoản chưa có save, rồi đồng bộ các lần lưu tiếp theo. Mật khẩu chỉ gửi trong request đăng nhập/đăng ký, không lưu vào file save.

### Backend tài khoản và cloud save

Cài Flask và khởi chạy backend từ thư mục dự án:

```powershell
python -m pip install -r backend\requirements.txt
.\backend\start.ps1
```

Giữ cửa sổ backend mở rồi chạy game. API mặc định là `http://127.0.0.1:5000`; có thể đổi URL cho game bằng biến môi trường `PIXELGAME_BACKEND_URL`. Save được đồng bộ sau một khoảng chờ ngắn khi game lưu và được thử đồng bộ lần cuối khi thoát. Nếu backend không kết nối được, lỗi sẽ hiện trong game và bản save local vẫn được giữ.

#### Tài khoản quản trị

Để tạo tài khoản admin riêng, đặt username và nhập mật khẩu ẩn trong PowerShell rồi khởi chạy backend:

```powershell
$env:PIXELGAME_ADMIN_USERNAME = "emberadmin"
$secret = Read-Host "Admin password (12-128 characters)" -AsSecureString
$passwordPointer = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secret)
try {
    $env:PIXELGAME_ADMIN_PASSWORD = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($passwordPointer)
    .\backend\start.ps1
}
finally {
    [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($passwordPointer)
    Remove-Item Env:PIXELGAME_ADMIN_PASSWORD -ErrorAction SilentlyContinue
}
```

Username dài 3-24 ký tự; mật khẩu dài 12-128 ký tự. Không lưu mật khẩu vào repository. Backend tạo hoặc cập nhật tài khoản admin được cấu hình; tài khoản đăng ký thông thường luôn chỉ có quyền player. Khi khởi động backend lần sau, nhập lại cùng mật khẩu để giữ thông tin đăng nhập admin hiện tại.

Sau khi đăng nhập tài khoản admin trong game, nhấn `O` → **Administrator: edit game balance**. Chọn giá trị bằng `Up` / `Down`, nhấn `Enter` để nhập giá trị JSON cùng kiểu dữ liệu, rồi nhấn `S` để lưu. Cấu hình đã lưu được dùng cho người chơi khi đăng nhập; những cấu hình giữ nguyên cấu trúc bắt buộc của game sẽ được kiểm tra trước khi lưu.

#### Extension đồ họa

Trong game nhấn `O` → **Graphics extensions**, nhập URL HTTPS trực tiếp tới ảnh PNG rồi nhấn `Enter` để tải. Ảnh giới hạn 10 MB và 2048 × 2048 pixel; dùng `Left` / `Right` để chọn ảnh làm đồ họa nhân vật. Ảnh lưu trong thư mục `extensions/` và được nạp lại lần chạy sau. Extension chỉ nhận ảnh PNG, không tải hay thực thi mã plugin.

## Điều khiển

| Phím | Tác dụng |
| --- | --- |
| `WASD` | Di chuyển |
| `Shift` | Chạy, dùng stamina |
| `Space` | Né đòn, dùng stamina và có thời gian bất tử ngắn |
| `J` / Chuột trái | Đánh thường |
| `K` | Heavy attack, gây sát thương cao và tốn stamina |
| `F1` / `F2` / `F3` / `F4` | Dùng một trong bốn skill riêng của class, có hồi chiêu |
| `F6` | Dùng skill đặc biệt của class khi đạt level 50 |
| `L` / nút **RANK** góc trên bên phải | Mở hai bảng riêng: lực chiến và leo tháp |
| `E` | Nói chuyện, mở rương, vào Boss Room sau khi hạ Elite, hoặc mở cổng dịch chuyển |
| `I` | Túi đồ; `Enter` dùng potion hoặc trang bị item |
| `G` | Mở cửa hàng gem; trong Inventory cũng có thể bấm nút **TOP UP** |
| `Tab` | Mở/đóng giao diện các món đồ đang trang bị |
| `B` | Mở/đóng Storage để quản lý hành trang, kho và trang bị |
| `1` / `2` / `3` / `4` | Dùng potion đã gán vào ô nhanh tương ứng |
| `M` | Mở bảng chọn map tại Town |
| `O` | Cài đặt |
| `F5` | Lưu; `Esc` tạm dừng |
| `F10` / `F11` | Toàn màn hình / bật tắt FPS |

Trong danh sách NPC hoặc giao diện: dùng `Up` / `Down`, `Enter` để chọn; nhấn `Esc` để đóng. Ở Merchant, `Backspace` mở túi đồ để bán item. Trong Inventory, `Backspace` bán item đang chọn.

Trên Expedition Board, chọn **Tutorial - Training Grounds** (nằm trên Ruins) để xem hướng dẫn điều khiển và tập an toàn với bia có thể hồi lại. Bấm trực tiếp vào thẻ Tutorial hoặc map đã mở để đi tới đó ngay; map bị khóa vẫn yêu cầu hạ boss map trước. Từ Tutorial trở đi, mỗi map có hai cổng dịch chuyển ở hai đầu. Đến gần cổng và nhấn `E` để chọn Town hoặc một map đã mở khóa; cả hai cổng đều đưa ra cùng danh sách đích, map chưa mở khóa không thể chọn.

Trong Inventory hoặc ngăn Backpack của Storage, chọn potion rồi nhấn `1`, `2`, `3` hoặc `4` để gán vào ô nhanh tương ứng. Storage hiển thị nhân vật cùng sáu ô trang bị ở bên trái và danh sách Backpack/Storage bên cạnh. Dùng `Left` / `Right` để đổi danh sách; `Enter` cất/lấy đồ, `E` mặc equipment đã chọn, `U` dùng potion, `PageUp` / `PageDown` đổi thứ tự đồ trong Backpack. Nhấn `Q` hoặc bấm chuột vào một ô trang bị để chọn ô; dùng `Up` / `Down` rồi `Enter` để gỡ món đang mặc. Có thể bấm trực tiếp item hoặc ô đồ để chọn. Storage và ô potion được lưu trong `save.json`.

Ví gem xuất hiện trên HUD cạnh chỉ số ATK/DEF/CRIT và trong Inventory cạnh gold. Nhấn `G` hoặc bấm **TOP UP** trong Inventory để xem các gói gem mẫu từ [`data/game_balance.json`](data/game_balance.json); chọn gói rồi nhấn `Enter` để cộng gem demo vào ví. Đây chỉ là luồng offline để thử giao diện, không thu tiền và không thay thế xác nhận giao dịch. Ví được lưu trong `save.json` dưới `wallet` (có `schemaVersion` riêng); hiện API chỉ xác thực tài khoản và lưu/đọc save, không xử lý thanh toán hay bảo vệ số dư gem khỏi chỉnh sửa từ client.

NPC **Stat Trainer** ở trong Town Market cho phép phân bổ điểm chỉ số: mỗi lần lên level nhận 5 điểm, có thể dùng cho ATK (+1), DEF (+1), Max HP (+10) hoặc Max Stamina (+10). Điểm chưa dùng và chỉ số đã nâng được lưu trong `save.json`. Khi bị hạ, player chỉ mất một phần gold; level và EXP không bị trừ.

NPC **Skill Trainer** ở trong Town Market, cạnh các NPC dịch vụ, cho phép học và nâng cấp skill của class hiện tại. Mỗi lần lên level nhận 1 skill point riêng (không dùng chung với stat point); skill đầu tiên của mỗi class được mở sẵn và ba skill còn lại tốn 1 điểm mỗi skill. Skill đã học bắt đầu ở level 1, tối đa level 5; nâng từ level hiện tại tốn số skill point bằng level hiện tại. Mỗi level tăng 12% hiệu lực của skill (sát thương, buff/debuff, phạm vi và thời lượng) và giảm cooldown tương ứng. Bốn ô skill nằm ngay dưới bốn ô potion hotbar ở góc trái, hiển thị phím, tên, level, trạng thái và cooldown; skill đặc biệt `F6` nằm cạnh đó khi đạt level 50. Điểm skill, skill đã học và level từng skill được lưu trong `save.json`.

Nhân vật đạt tối đa level 50. Ở level 50, mở skill đặc biệt riêng cho từng class bằng `F6` và NPC **Class Shifter** xuất hiện tại Town. Người chơi được đổi class miễn phí một lần; những lần sau cần **Class Change Ticket** mua tại Merchant với giá 250.000 gold. Đổi class giữ nguyên level, EXP, điểm chỉ số, trang bị và tiến trình skill đã học.

Mỗi món Equipment có chỉ số **Combat Power** tính từ các stat; chỉ số này được lưu cùng item và hiển thị trong Inventory/Storage/trang Equipment. Tổng lực chiến của nhân vật hiển thị dưới dòng ATK/DEF/CRIT trên HUD và ở trang Equipment. Hai bảng BXH riêng được lưu cục bộ trong `combat_power_leaderboard.json` và `tower_leaderboard.json`.

Blacksmith nâng cấp vũ khí tối đa level 25; mỗi cấp tăng 4 ATK. Ở level 25 mở passive **Ember Echo**, có 20% cơ hội tăng sát thương đòn đánh lên 1,5 lần. Cấp vũ khí và ATK cộng thêm được lưu trong `save.json`.

## Nội dung có thể chơi

- **Town:** safe zone với Guide, Expedition Board, Blacksmith, Merchant, Reforge Keeper, Potion Brewer, Equipment Guide, Stat Trainer và Skill Trainer. Class Shifter chỉ xuất hiện từ level 50.
- **Tutorial - Training Grounds:** khu tập luyện an toàn có bia tập đánh tự hồi và hướng dẫn điều khiển luôn hiển thị; hai cổng ở hai đầu map mở danh sách Town và những map đã mở khóa.
- **Ruins:** 30 Blue/Red Slime xuất hiện thành các bầy 5–8 con; tàn tích cột đá và đống gạch đổ tạo chỗ nấp; năm rương, một Elite Room và Ruin Warden.
- **Fortress:** 30 Knight/Wolf xuất hiện thành các bầy 5–8 con; rào chắn gỗ và thùng tiếp tế tạo vật cản trên chiến trường; năm rương, một Elite Room và Iron Regent.
- **Kingdom:** 30 Knight/Dark Knight xuất hiện thành các bầy 5–8 con; trụ đá và tinh thể ma thuật làm địa hình đặc trưng; năm rương, một Elite Room và Dark Sovereign.
- **Tower of Trials:** mở cổng tại Kingdom sau khi hạ Dark Sovereign; tháp có 25 tầng, mỗi tầng một boss riêng mạnh dần. Hall of Climbers lưu top 10 kỷ lục cao nhất cục bộ; khi đăng nhập, kỷ lục hiển thị theo username cùng lực chiến. Tầng 5, 10, 15, 20 và 25 đảm bảo rơi một trang bị Epic. Có thể mở trực tiếp bằng `E` tại Hall hoặc chọn bảng leo tháp từ nút **RANK** ở góc trên bên phải.
- Quái có tầm phát hiện, tầm đánh và khoảng quay về riêng. Chúng truy đuổi người chơi trong lãnh địa, một số tìm cách vòng ra sau, còn từng bầy luân phiên tối đa ba lượt tấn công để tránh dồn mọi đòn cùng lúc. Đòn đánh thường chỉ trúng mục tiêu đầu tiên nằm theo hướng vung vũ khí.
- Chướng ngại vật có hình dáng và bố cục riêng theo từng map, cản đường di chuyển của người chơi và quái nhưng chừa lối đi tới cổng, rương và khu vực Elite/Boss.
- Mỗi map chiến đấu có mùa luân phiên giữa xuân, hạ, thu, đông và thời tiết ngẫu nhiên: trời quang, mưa hoặc tuyết. Hiệu ứng thời tiết nhìn thấy được; nhiệt độ và thời tiết thay đổi tốc độ, thể lực, sát thương và tầm phát hiện của người chơi/quái theo cấu hình.
- Đánh bại 15 trong 30 quái thường sẽ tự triệu hồi Elite tại Elite Room; không cần dọn sạch map hoặc nhấn `E` để bắt đầu trận. Chỉ sau khi hạ Elite, Boss Room mới mở; tiếp cận và nhấn `E` để vào. Mỗi boss có ba thanh HP; chiến thắng mở vùng tiếp theo. Sau khi hạ boss cuối, đi tới cổng mới xuất hiện tại Kingdom để dịch chuyển đến tháp. Trong tháp, nhấn `E` tại bảng để xem xếp hạng, hoặc tại cửa tháp để đánh tầng tiếp theo.
- Ba class có chỉ số, tầm đánh, kỹ năng và passive riêng: Knight tầm trung, Lancer tầm xa, Tanker cận chiến; Knight có 30% cơ hội gây gấp đôi sát thương một đòn; Lancer có 30% cơ hội đánh nhanh gấp đôi trong 1 giây; Tanker có 30% cơ hội phản lại 200% sát thương nhận vào. Tầm đánh của quái thường và Elite được tăng; tầm đánh boss tăng mạnh theo từng phase. Có đi bộ, chạy, né, đánh thường, heavy attack, critical, hitbox/hurtbox, sát thương, knockback, stamina và lên cấp.
- Có HUD, camera, bản đồ tile vẽ bằng hình khối, chướng ngại vật, minimap và trạng thái AI.
- Rương, quái, Elite và Boss cho vàng/EXP/item. Boss đảm bảo rơi Legend; túi đồ có giới hạn 24 slot, Storage riêng không giới hạn, bốn ô potion nhanh và sáu slot trang bị. Có potion buff/debuff, shop, bán item, upgrade và reforge.
- Tiến trình, class, level, EXP, vàng, túi đồ, trang bị, map đã mở, rương đã mở, tầng tháp cao nhất và tiến độ boss được lưu trong `save.json`. Bảng xếp hạng cục bộ được lưu trong `tower_leaderboard.json`.

## Thông số và cân bằng

[`data/game_balance.json`](data/game_balance.json) là nguồn cấu hình của game: chỉ số ba class; nhóm quái, HP, ATK, DEF và phần thưởng từng map; 25 tên boss tháp và hệ số tăng sức mạnh theo tầng; skill đặc biệt; level tối đa và giá vé đổi class; stamina/cooldown; 30 quái mỗi map chia thành bầy 5–8 con, mở Elite sau 15 mạng; tầm phát hiện/tấn công và chiến thuật bầy; hệ số tác động của bốn mùa, ba kiểu thời tiết lên người chơi/quái; ba thanh HP mỗi boss; trạng thái buff/debuff; giá potion/upgrade/reforge; giới hạn túi đồ; tỉ lệ Legend từ Chest (1%), Elite (5%), Boss (100%); và hệ số sức mạnh quái. HP, ATK, DEF của mọi quái thường, Elite và Boss hiện được nhân 3; HP mỗi thanh Boss cũng nhân 3. Số liệu cân bằng có thể chỉnh tại JSON mà không cần sửa mã gameplay.

Map hiện được vẽ và va chạm bằng code, chưa phải tilemap nhập từ Tiled. Cửa sổ hỗ trợ HiDPI và khử răng cưa MSAA 4x; boss tháp có màu nhận diện riêng theo từng tầng. Art, animation và audio cũng đang là placeholder vẽ bằng Raylib.

Giao diện sử dụng font Roboto được phân phối theo SIL Open Font License; giấy phép đi kèm tại [`assets/fonts/OFL.txt`](assets/fonts/OFL.txt).

## Build

Yêu cầu CMake 3.24+, C++17, MSYS2 MinGW-w64 và Ninja. CMake tự tải Raylib 5.5 cùng thư viện header-only `nlohmann/json` có kiểm tra SHA-256 vào `build/`.

```powershell
cmake -S . -B build -G Ninja
cmake --build build
.\build\PixelGame.exe
```

Trong VS Code, mở **Terminal → Run Task → PixelGame: Run** để build rồi chạy; dùng **Terminal → Run Task → PixelGame: Build** để chỉ build.
