VN_LunarCalendar v1.0 - Lịch âm Việt Nam cho đồng hồ taskbar (Windows 10 và Windows 11)
=======================================================================================
  Lịch âm Việt Nam siêu nhẹ viết bằng C++17 / Win32 thuần theo kiến trúc MVC rõ ràng, tự đồng bộ
  Sáng/Tối và màu nhấn của Windows 10/11 với giao diện Fluent khử răng cưa. Đầy đủ Âm lịch 1950–2150,
  Can Chi, Đêm Giao thừa (29/30 Tết), 24 Tiết khí, Ngày & Giờ Hoàng Đạo, Đổi ngày Âm ↔ Dương,
  Quản lý sự kiện cá nhân (Thêm / Sửa / Xóa / Sao lưu / Nhập file với đếm ngược thông minh),
  nhắc trước 1 / 3 / 7 ngày (tự nhắc ngay khi mở khóa màn hình qua 00:00), dò đồng hồ Windows 11
  bằng UI Automation, điều hướng lưới lịch bằng bàn phím, khôi phục mặc định 1 chạm và đóng gói
  Dual Release.

CÁCH DÙNG
  - Bấm đồng hồ taskbar: mở/đóng lịch (hỗ trợ Windows 10, Windows 11 XAML qua UI Automation + fallback
    và Auto-hide taskbar đa màn hình).
  - Điều hướng lưới lịch bằng bàn phím:
      • Phím mũi tên (← ↑ → ↓): di chuyển ô ngày đang chọn (tự động lật tháng/năm khi chạm biên).
      • PageUp / PageDown: chuyển tháng trước / tháng sau (hoặc trang Tháng / Năm).
      • Enter: mở nhanh hộp thoại thêm sự kiện cho ngày đang chọn.
      • Home: quay về ngày hôm nay.   • Ctrl+C: sao chép thông tin ngày.   • Esc: quay lại / đóng lịch.
  - Phím tắt mở/đóng lịch: mặc định Win+Alt+L (đổi sang Ctrl+Alt+L, Win+N hoặc Tắt trong Cấu hình).
  - Icon khay hệ thống: hiển thị động số ngày âm hôm nay (tự đổi màu đỏ vào Mùng 1, Rằm, lễ lớn);
    bấm trái để mở/đóng lịch, bấm phải để mở menu.
  - Nhắc nhở thông minh: gửi thông báo Windows 1 lần/ngày, tùy chỉnh nhắc trước 1 / 3 / 7 ngày cho
    sự kiện cá nhân và bật/tắt độc lập nhắc Mùng 1, Ngày Rằm & Lễ lớn trong Cấu hình; tự hoãn khi
    máy đang khóa và nhắc ngay lúc mở khóa màn hình (`WTS_SESSION_UNLOCK`).
  - Quản lý sự kiện cá nhân: bấm "Sự kiện cá nhân" trong Cấu hình (hoặc chuột phải khay / lịch ->
    "Quản lý sự kiện cá nhân...") để xem danh sách sắp tới kèm đếm ngược, Thêm / Sửa / Xóa trực tiếp,
    Sao lưu ra file .txt hoặc Nhập file (tự lọc trùng lặp & bảo toàn dòng chú thích #).
  - Thêm nhanh sự kiện: chuột phải vào ngày bất kỳ -> "Thêm sự kiện cho ngày này..." (nhập/sửa trực tiếp
    Ngày, Tháng, Năm, Âm/Dương, tháng nhuận và lặp lại hằng năm).
  - Chọn nhanh Tháng & Năm: bấm tiêu đề "Tháng ..., Năm ..." để nhảy nhanh Tháng / Năm (kèm Can Chi).
  - Bấm vào ngày/badge âm lịch ở phần đầu hoặc nút "Hôm nay" (phím Home) để quay về hôm nay.
  - Đổi ngày Âm ↔ Dương: bấm "Đổi ngày" ở thanh dưới lịch (hỗ trợ Tab/Enter/Esc & tháng nhuận),
    xem kết quả tức thì và bấm "Xem trên lịch" để nhảy thẳng tới ngày đó.
  - Thẻ thông tin ngày: ngày dương/âm, badge Ngày Hoàng Đạo, Can Chi, lễ, Tiết khí, sự kiện cá nhân
    và Giờ Hoàng Đạo. Chấm vàng = sự kiện cá nhân, chấm xanh ngọc = ngày giao Tiết khí.
  - Sao chép nhanh: bấm "Sao chép", chuột phải vào ngày, hoặc nhấn Ctrl+C.
  - Mở EXE thủ công: hiện cửa sổ Cấu hình; mở với tham số --auto (khi Windows khởi động): chạy nền.

BUILD & ĐÓNG GÓI PHÁT HÀNH
  - Chạy build.bat       : tự tìm MSYS2/MinGW-w64 hoặc tự chuyển sang Visual Studio (MSVC).
  - Chạy "build.bat test": biên dịch và chạy toàn bộ kiểm thử MVC.
  - Đóng gói phát hành   : powershell -ExecutionPolicy Bypass -File release.ps1
      (tự động chạy test -> build -> tạo release, biên dịch Setup EXE nếu máy có Inno Setup 6).

CÀI ĐẶT & GỠ CÀI ĐẶT
  - Bản Portable: giải nén và chạy thẳng VN_LunarCalendar.exe (không cần cài đặt).
  - Bản Cài đặt (Setup EXE): cài vào %LOCALAPPDATA%\VN_LunarCalendar không cần quyền Admin,
    tự đóng bản cũ khi nâng cấp và hỗ trợ tùy chọn khởi động cùng Windows.
  - Gỡ cài đặt: mở Settings -> Apps -> VN Lunar Calendar -> Uninstall; tự dọn sạch khóa Registry
    và hỏi người dùng có giữ lại file sự kiện cá nhân (events.txt) hay không.
