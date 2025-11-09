import { initializeApp } from "firebase/app";
import { getDatabase } from "firebase/database";
import { getAuth } from "firebase/auth";

const firebaseConfig = {
  apiKey: "AIzaSyAYNJTrm5YCvfijQCvZzaH2JioaldK7UJM",
  authDomain: "smart-parking-system-5266f.firebaseapp.com",
  databaseURL:
    "https://smart-parking-system-5266f-default-rtdb.asia-southeast1.firebasedatabase.app",
  projectId: "smart-parking-system-5266f",
  storageBucket: "smart-parking-system-5266f.firebasestorage.app",
  messagingSenderId: "946181511255",
  appId: "1:946181511255:web:0849331e11624a4f3aab12",
};

const app = initializeApp(firebaseConfig);

export const db = getDatabase(app);
export const auth = getAuth(app);
