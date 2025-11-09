// src/App.jsx - CODE ĐÃ TINH CHỈNH CẤU TRÚC GIAO DIỆN

import { useState, useEffect, useMemo } from "react";
import "./App.css";

import { auth, db } from "./firebase";

import {
  signInWithEmailAndPassword,
  onAuthStateChanged,
  signOut,
} from "firebase/auth";

import { ref, onValue, update, remove, set } from "firebase/database";

function App() {
  // === PHẦN 1: LOGIC ĐĂNG NHẬP (Giữ nguyên) ===
  const [email, setEmail] = useState("");
  const [password, setPassword] = useState("");
  const [error, setError] = useState("");
  const [isLoggedIn, setIsLoggedIn] = useState(false);
  const [loading, setLoading] = useState(true);
  const handleLogin = (e) => {
    e.preventDefault();
    setError("");
    signInWithEmailAndPassword(auth, email, password)
      .then(() => {
        setIsLoggedIn(true);
      })
      .catch((error) => {
        setError("Email hoặc mật khẩu không đúng!");
      });
  };
  const handleLogout = () => {
    signOut(auth);
  };
  useEffect(() => {
    const unsubscribe = onAuthStateChanged(auth, (user) => {
      if (user) {
        setIsLoggedIn(true);
      } else {
        setIsLoggedIn(false);
      }
      setLoading(false);
    });
    return () => unsubscribe();
  }, []);

  // === PHẦN 2: LOGIC DASHBOARD & DATA (Giữ nguyên) ===
  const [settings, setSettings] = useState(null);
  const [cards, setCards] = useState([]);
  const [newPrice, setNewPrice] = useState(0);
  const [newLimit, setNewLimit] = useState(0);
  const [newAdminPin, setNewAdminPin] = useState("");
  const [newCardUid, setNewCardUid] = useState("");
  const [newCardName, setNewCardName] = useState("");

  // Lắng nghe Firebase và đồng bộ form (Giữ nguyên)
  useEffect(() => {
    if (!isLoggedIn) return;
    const settingsRef = ref(db, "/settings");
    const unsubscribeSettings = onValue(settingsRef, (snapshot) => {
      const data = snapshot.val();
      if (data) {
        setSettings(data);
        setNewAdminPin(data.adminPIN || "");
      } else {
        setSettings({});
      }
    });
    const cardsRef = ref(db, "/cards");
    const unsubscribeCards = onValue(cardsRef, (snapshot) => {
      const data = snapshot.val();
      if (data) {
        const cardList = Object.keys(data).map((uid) => ({
          uid: uid,
          ...data[uid],
        }));
        setCards(cardList);
      } else {
        setCards([]);
      }
    });
    return () => {
      unsubscribeSettings();
      unsubscribeCards();
    };
  }, [isLoggedIn]);
  useEffect(() => {
    if (settings) {
      setNewPrice(settings.pricePerUse || 0);
      setNewLimit(settings.limit || 0);
    }
  }, [settings]);

  // HÀM UPDATE / RESET / DELETE (Giữ nguyên logic)
  const handleUpdateSettings = () => {
    const settingsRef = ref(db, "/settings");
    update(settingsRef, {
      pricePerUse: parseInt(newPrice),
      limit: parseInt(newLimit),
    })
      .then(() => {
        alert("Cập nhật giá vé và giới hạn thành công!");
      })
      .catch((err) => alert("Lỗi: " + err.message));
  };
  const handleChangeAdminPin = () => {
    const newPin = window.prompt(
      "Nhập mật khẩu PIN Admin mới (4-10 chữ số):",
      ""
    );
    if (!newPin || newPin.trim() === "") {
      return;
    }
    if (!/^\d+$/.test(newPin) || newPin.length < 4 || newPin.length > 10) {
      alert("Lỗi: PIN Admin phải là dãy số từ 4-10 chữ số!");
      return;
    }
    if (window.confirm(`Bạn có chắc muốn đổi PIN Admin thành: ${newPin}?`)) {
      const pinRef = ref(db, "/settings/adminPIN");
      set(pinRef, newPin)
        .then(() => {
          alert(`Đã đổi PIN Admin thành công thành: ${newPin}!`);
          setNewAdminPin(newPin);
        })
        .catch((err) => alert("Lỗi: " + err.message));
    }
  };
  const inParkingCount = useMemo(() => {
    return cards.filter((card) => card.status === "IN").length;
  }, [cards]);
  const handleAddNewCard = (e) => {
    e.preventDefault();
    if (!newCardUid || !newCardName) {
      alert("Vui lòng nhập cả UID và Tên!");
      return;
    }
    const uid = newCardUid.toUpperCase().trim();
    const cardRef = ref(db, `/cards/${uid}`);
    set(cardRef, {
      name: newCardName.trim(),
      balance: 0,
      status: "OUT",
      timeIn: "",
      timeOut: "",
    })
      .then(() => {
        alert(`Đã thêm thẻ ${uid} - ${newCardName} thành công!`);
        setNewCardUid("");
        setNewCardName("");
      })
      .catch((err) => alert("Lỗi: " + err.message));
  };
  const handleResetBalance = (uid) => {
    if (window.confirm(`Bạn có chắc muốn reset số dư của thẻ ${uid} về 0?`)) {
      const cardRef = ref(db, `/cards/${uid}`);
      update(cardRef, { balance: 0 })
        .then(() => alert(`Đã reset số dư thẻ ${uid}`))
        .catch((err) => alert("Lỗi: " + err.message));
    }
  };
  const handleDeleteCard = (uid) => {
    if (
      window.confirm(`CẢNH BÁO: Bạn có chắc muốn XÓA VĨNH VIỄN thẻ ${uid}?`)
    ) {
      const cardRef = ref(db, `/cards/${uid}`);
      remove(cardRef)
        .then(() => alert(`Đã xóa thẻ ${uid}`))
        .catch((err) => alert("Lỗi: " + err.message));
    }
  };
  const handleEditName = (uid, currentName) => {
    const newName = window.prompt("Nhập tên mới cho thẻ:", currentName || "");
    if (newName && newName.trim() !== "") {
      const cardRef = ref(db, `/cards/${uid}`);
      update(cardRef, { name: newName.trim() })
        .then(() => alert("Cập nhật tên thành công!"))
        .catch((err) => alert("Lỗi: " + err.message));
    }
  };

  // === PHẦN 3: GIAO DIỆN (Render) ===

  if (loading) {
    return <div className="loading">Đang tải...</div>;
  }
  if (!isLoggedIn) {
    return (
      <div className="auth-page">
        <div className="login-container">
          <form onSubmit={handleLogin}>
            <h2>Đăng nhập Dashboard</h2>
            <p>Dùng tài khoản admin bạn đã tạo ở Bước 3.</p>
            <div className="input-group">
              <label>Email</label>
              <input
                type="email"
                placeholder="admin@gmail.com"
                value={email}
                onChange={(e) => setEmail(e.target.value)}
              />
            </div>
            <div className="input-group">
              <label>Password</label>
              <input
                type="password"
                placeholder="Mật khẩu của bạn"
                value={password}
                onChange={(e) => setPassword(e.target.value)}
              />
            </div>
            <button type="submit">Đăng nhập</button>
            {error && <p className="error-message">{error}</p>}
          </form>
        </div>
      </div>
    );
  }

  // --- Nếu ĐÃ đăng nhập, hiển thị Dashboard ---
  return (
    <div className="dashboard-container">
      <header>
        <h1>Smart Parking Dashboard</h1>
        <div className="admin-actions">
          <button
            onClick={handleChangeAdminPin}
            className="action-button reset"
          >
            🔑 Đổi Mật khẩu PIN
          </button>
          <button onClick={handleLogout} className="logout-button">
            Đăng xuất
          </button>
        </div>
      </header>

      <main>
        {/* --- BỐ CỤC 3 CỘT - TOP ROW --- */}
        <div className="top-action-grid">
          {/* Cột 1: Thống kê Xe Đang Đỗ */}
          <div className="action-card stats-card">
            <div className="card-header">Xe Đang Đỗ</div>
            <div className="card-body">
              <div className="card-value-display">
                <span className="card-value blue-text">{inParkingCount}</span>
                <span className="card-unit"></span>
              </div>
            </div>
          </div>

          {/* Cột 2: Cài đặt Hệ thống */}
          <div className="action-card settings-action-card">
            <div className="card-header">Cài đặt Hệ thống</div>
            <div className="card-body">
              <div className="settings-form">
                <div className="input-group">
                  <label>Giá vé (pricePerUse)</label>
                  <input
                    type="number"
                    value={newPrice}
                    onChange={(e) => setNewPrice(e.target.value)}
                  />
                </div>
                <div className="input-group">
                  <label>Giới hạn số dư (limit)</label>
                  <input
                    type="number"
                    value={newLimit}
                    onChange={(e) => setNewLimit(e.target.value)}
                  />
                </div>
                <button onClick={handleUpdateSettings}>Lưu Cài Đặt</button>
              </div>
            </div>
          </div>

          {/* Cột 3: Thêm thẻ mới */}
          <div className="action-card add-card-action-card">
            <div className="card-header">Thêm Thẻ Mới</div>
            <div className="card-body">
              <form onSubmit={handleAddNewCard} className="settings-form">
                <div className="input-group">
                  <label>Card UID</label>
                  <input
                    type="text"
                    value={newCardUid}
                    onChange={(e) => setNewCardUid(e.target.value)}
                    placeholder="Quét thẻ trên ESP32 để xem UID"
                  />
                </div>
                <div className="input-group">
                  <label>Tên chủ thẻ (Name)</label>
                  <input
                    type="text"
                    value={newCardName}
                    onChange={(e) => setNewCardName(e.target.value)}
                    placeholder="VD: Nguyễn Văn A"
                  />
                </div>
                <button type="submit" className="action-button edit">
                  ➕ Thêm thẻ
                </button>
              </form>
            </div>
          </div>
        </div>

        {/* --- Khu vực Quản lý Thẻ (Bảng) --- */}
        <div className="widget-container full-table">
          <h2>Quản Lý Thẻ ({cards.length} thẻ tổng cộng)</h2>
          <div className="table-container">
            <table>
              <thead>
                <tr>
                  <th>Card UID</th>
                  <th>Tên (Name)</th>
                  <th>Trạng thái (Status)</th>
                  <th>Số dư (Balance)</th>
                  <th>Giờ vào (Time In)</th>
                  <th>Giờ ra (Time Out)</th>
                  <th>Hành động</th>
                </tr>
              </thead>
              <tbody>
                {cards.map((card) => (
                  <tr key={card.uid}>
                    <td className="uid-cell">{card.uid}</td>
                    <td>{card.name || "---"}</td>
                    <td
                      style={{
                        color: card.status === "IN" ? "#17a2b8" : "#dc3545",
                      }}
                    >
                      <b>{card.status}</b>
                    </td>
                    <td
                      style={{
                        color:
                          card.balance >= (settings?.limit || 0)
                            ? "#dc3545"
                            : "green",
                      }}
                    >
                      {card.balance.toLocaleString("vi-VN")} VND
                    </td>
                    <td>{card.timeIn || "---"}</td>
                    <td>{card.timeOut || "---"}</td>
                    <td className="actions-cell">
                      <button
                        className="action-button edit"
                        onClick={() => handleEditName(card.uid, card.name)}
                      >
                        Sửa Tên
                      </button>
                      <button
                        className="action-button reset"
                        onClick={() => handleResetBalance(card.uid)}
                      >
                        Reset Dư
                      </button>
                      <button
                        className="action-button delete"
                        onClick={() => handleDeleteCard(card.uid)}
                      >
                        Xóa Thẻ
                      </button>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </div>
      </main>
    </div>
  );
}

export default App;
