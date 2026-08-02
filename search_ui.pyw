import tkinter as tk
from tkinter import ttk, filedialog, messagebox
import subprocess
import threading
import os
import sys
import json
import hashlib

os.chdir(os.path.dirname(os.path.abspath(__file__)))

DB_FILE = "indexed_folders.json"

class SearchApp:
    def __init__(self, root):
        self.root = root
        self.root.title("Antigravity Search")
        self.root.geometry("900x650")
        self.root.configure(bg="#1e1e1e")
        
        # Load DB
        self.folders = {}
        if os.path.exists(DB_FILE):
            try:
                with open(DB_FILE, "r") as f:
                    self.folders = json.load(f)
            except Exception:
                pass
                
        # Style
        self.style = ttk.Style()
        self.style.theme_use("clam")
        self.style.configure(".", background="#1e1e1e", foreground="#ffffff", font=("Segoe UI", 10))
        self.style.configure("TButton", background="#333333", foreground="#ffffff", padding=5)
        self.style.map("TButton", background=[("active", "#555555")])
        self.style.configure("TLabel", background="#1e1e1e", foreground="#ffffff")
        self.style.configure("TListbox", background="#2d2d2d", foreground="#ffffff")
        self.style.configure("TEntry", fieldbackground="#2d2d2d", foreground="#ffffff", borderwidth=0)
        self.style.configure("Header.TLabel", font=("Segoe UI", 16, "bold"), padding=10)
        
        # Header
        header = ttk.Label(root, text="Antigravity Semantic Search", style="Header.TLabel")
        header.pack(fill=tk.X)
        
        # Main Frame
        main_frame = ttk.Frame(root)
        main_frame.pack(fill=tk.BOTH, expand=True, padx=20, pady=10)
        
        # Left Panel (Folders)
        left_panel = ttk.Frame(main_frame)
        left_panel.pack(side=tk.LEFT, fill=tk.Y, padx=(0, 10))
        
        ttk.Label(left_panel, text="Target Folders:").pack(anchor=tk.W, pady=(0, 5))
        
        self.folder_listbox = tk.Listbox(left_panel, bg="#2d2d2d", fg="#ffffff", selectbackground="#007acc", borderwidth=0, highlightthickness=1, highlightcolor="#555555", width=35)
        self.folder_listbox.pack(fill=tk.Y, expand=True)
        self.update_listbox()
        
        btn_frame1 = ttk.Frame(left_panel)
        btn_frame1.pack(fill=tk.X, pady=(5, 2))
        ttk.Button(btn_frame1, text="Add Folder", command=self.add_folder).pack(side=tk.LEFT, expand=True, fill=tk.X, padx=(0, 2))
        ttk.Button(btn_frame1, text="Remove", command=self.remove_folder).pack(side=tk.LEFT, expand=True, fill=tk.X, padx=(2, 0))
        
        btn_frame2 = ttk.Frame(left_panel)
        btn_frame2.pack(fill=tk.X, pady=(0, 5))
        ttk.Button(btn_frame2, text="Index Selected", command=self.index_folder).pack(side=tk.LEFT, expand=True, fill=tk.X)
        
        # Right Panel (Search)
        right_panel = ttk.Frame(main_frame)
        right_panel.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        
        # Search Bar
        search_frame = ttk.Frame(right_panel)
        search_frame.pack(fill=tk.X, pady=(0, 10))
        
        self.search_var = tk.StringVar()
        search_entry = ttk.Entry(search_frame, textvariable=self.search_var, font=("Segoe UI", 12))
        search_entry.pack(side=tk.LEFT, fill=tk.X, expand=True, ipady=4)
        search_entry.bind("<Return>", lambda e: self.perform_search())
        
        ttk.Button(search_frame, text="Search", command=self.perform_search).pack(side=tk.LEFT, padx=(5, 0))
        
        # Status
        self.status_var = tk.StringVar()
        self.status_var.set("Ready.")
        ttk.Label(right_panel, textvariable=self.status_var, font=("Segoe UI", 9, "italic")).pack(anchor=tk.W, pady=(0, 5))
        
        # Results Text
        self.results_text = tk.Text(right_panel, bg="#2d2d2d", fg="#ffffff", insertbackground="#ffffff", borderwidth=0, highlightthickness=1, highlightcolor="#555555", font=("Consolas", 10))
        self.results_text.pack(fill=tk.BOTH, expand=True)
        
        self.indexing = False

    def save_db(self):
        with open(DB_FILE, "w") as f:
            json.dump(self.folders, f)

    def update_listbox(self):
        self.folder_listbox.delete(0, tk.END)
        for folder in self.folders:
            self.folder_listbox.insert(tk.END, folder)

    def add_folder(self):
        folder = filedialog.askdirectory(title="Select Folder to Add")
        if folder:
            folder = os.path.normpath(folder)
            if folder not in self.folders:
                folder_hash = hashlib.md5(folder.encode('utf-8')).hexdigest()
                self.folders[folder] = folder_hash
                self.save_db()
                self.update_listbox()
            
    def remove_folder(self):
        sel = self.folder_listbox.curselection()
        if not sel:
            messagebox.showwarning("Warning", "Select a folder to remove.")
            return
        folder = self.folder_listbox.get(sel[0])
        del self.folders[folder]
        self.save_db()
        self.update_listbox()
        
    def index_folder(self):
        if self.indexing: return
        sel = self.folder_listbox.curselection()
        if not sel:
            messagebox.showwarning("Warning", "Select a folder to index.")
            return
            
        folder = self.folder_listbox.get(sel[0])
        folder_hash = self.folders[folder]
        out_dir = f"indices/{folder_hash}"
        
        self.indexing = True
        self.status_var.set(f"Indexing {folder}...")
        self.results_text.delete(1.0, tk.END)
        self.root.update_idletasks()
        
        threading.Thread(target=self._run_index, args=(folder, out_dir), daemon=True).start()
        
    def _run_index(self, folder, out_dir):
        try:
            os.makedirs(out_dir, exist_ok=True)
            cmd = ["main.exe", "index", "--out", out_dir, folder]
            proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, creationflags=subprocess.CREATE_NO_WINDOW, bufsize=1)
            
            for line in proc.stdout:
                self.root.after(0, self._append_text, line)
                
            proc.wait()
            if proc.returncode == 0:
                self.root.after(0, lambda: self.status_var.set("Indexing complete!"))
            else:
                self.root.after(0, lambda: self.status_var.set("Indexing failed (see log)."))
                
        except Exception as e:
            self.root.after(0, self._append_text, str(e))
        finally:
            self.indexing = False
            
    def _append_text(self, text):
        self.results_text.insert(tk.END, text)
        self.results_text.see(tk.END)

    def perform_search(self):
        if self.indexing: return
        query = self.search_var.get().strip()
        if not query: return
            
        if not self.folders:
            messagebox.showwarning("No Folders", "Please add at least one folder.")
            return
            
        self.status_var.set("Searching across modular indices...")
        self.results_text.delete(1.0, tk.END)
        self.root.update_idletasks()
        
        threading.Thread(target=self._run_search, args=(query,), daemon=True).start()
        
    def _run_search(self, query):
        try:
            indices = []
            for h in self.folders.values():
                indices.extend(["indices/" + h])
                
            cmd = ["main.exe", "search", query, "--indices"] + indices
            proc = subprocess.run(cmd, capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
            
            if proc.returncode != 0:
                self.root.after(0, self._append_text, f"Search failed:\n{proc.stderr}")
            else:
                self.root.after(0, self._show_search_results, proc.stdout)
                
        except Exception as e:
            self.root.after(0, self._append_text, str(e))
            
    def _show_search_results(self, text):
        self.status_var.set("Search complete.")
        self.results_text.delete(1.0, tk.END)
        
        # Configure tags
        self.results_text.tag_config("score", foreground="#00ff00", font=("Consolas", 10, "bold"))
        self.results_text.tag_config("link", foreground="#00BFFF", underline=True, font=("Consolas", 10, "bold"))
        self.results_text.tag_config("highlight", foreground="#FFD700", font=("Consolas", 10, "bold"))
        self.results_text.tag_config("divider", foreground="#555555")
        
        self.results_text.tag_bind("link", "<Enter>", lambda e: self.results_text.config(cursor="hand2"))
        self.results_text.tag_bind("link", "<Leave>", lambda e: self.results_text.config(cursor=""))
        
        query_words = [w.lower() for w in self.search_var.get().strip().split() if len(w) > 2]
        
        lines = text.strip().split("\n")
        
        link_index = 0
        self.link_callbacks = {}
        
        for line in lines:
            if not line.startswith("[RESULT]|||"):
                continue
                
            parts = line.split("|||")
            if len(parts) < 5:
                continue
                
            _, score_str, path, offset, snippet = parts
            try:
                score = float(score_str)
                pct = min(100, max(0, int(score * 250)))
            except:
                pct = 0
                
            self.results_text.insert(tk.END, "--------------------------------------------------\n", "divider")
            
            # Score
            self.results_text.insert(tk.END, f"[{pct}% Match] ", "score")
            
            # Link
            tag_name = f"link_{link_index}"
            self.results_text.tag_config(tag_name, foreground="#00BFFF", underline=True, font=("Consolas", 10, "bold"))
            self.results_text.tag_bind(tag_name, "<Enter>", lambda e: self.results_text.config(cursor="hand2"))
            self.results_text.tag_bind(tag_name, "<Leave>", lambda e: self.results_text.config(cursor=""))
            
            # Create a closure for the click event
            def make_click_handler(p=path, s=snippet):
                def handler(e):
                    self.root.clipboard_clear()
                    self.root.clipboard_append(s)
                    self.root.update()
                    try:
                        os.startfile(p)
                    except Exception as ex:
                        messagebox.showerror("Error", f"Could not open file:\n{ex}")
                return handler
                
            self.results_text.tag_bind(tag_name, "<Button-1>", make_click_handler())
            
            self.results_text.insert(tk.END, f"{path}\n", tag_name)
            
            # Snippet with highlighting
            words = snippet.split(" ")
            for w in words:
                clean_w = w.strip(".,;:!?()\"'")
                is_match = False
                for qw in query_words:
                    if qw in clean_w.lower() and len(qw) > 2:
                        is_match = True
                        break
                
                if is_match:
                    self.results_text.insert(tk.END, w + " ", "highlight")
                else:
                    self.results_text.insert(tk.END, w + " ")
            self.results_text.insert(tk.END, "\n")
            link_index += 1
            
        if link_index == 0:
            self.results_text.insert(tk.END, "No results found or indexing not complete.")
            
        self.results_text.insert(tk.END, "\n--------------------------------------------------\n", "divider")

if __name__ == "__main__":
    if not os.path.exists("main.exe"):
        messagebox.showerror("Error", "main.exe not found!")
        sys.exit(1)
    root = tk.Tk()
    app = SearchApp(root)
    root.mainloop()
