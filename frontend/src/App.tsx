import { ChangeEvent, DragEvent, FormEvent, useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  Check, ChevronRight, Cloud, CreditCard, Download, Eye, FileText, Film, Folder, FolderInput,
  FolderOpen, FolderPlus, HardDrive, Image as ImageIcon, LogOut, Moon, Music, Pencil, Play,
  QrCode, RefreshCw, Search, ShieldCheck, Sun, Trash2, Upload, User as UserIcon, Wallet, X,
} from 'lucide-react';
import { api, getSessionToken, setSessionToken } from './api';
import { FileCategory, FileItem, FolderItem, StorageStats, Tariff, User } from './types';

const CATEGORIES: { id: FileCategory; label: string }[] = [
  { id: 'all', label: 'Все файлы' },
  { id: 'image', label: 'Фото' },
  { id: 'video', label: 'Видео' },
  { id: 'audio', label: 'Музыка' },
  { id: 'document', label: 'Документы и др.' },
];

const TEXT_RE = /\.(txt|md|json|log|csv|xml|ya?ml|[jt]sx?|java|cpp|cc|h|hpp|py|sql|html|css|sh|env|ini)$/i;

const fmtBytes = (b: number) => {
  if (b < 1024) return `${b} Б`;
  const u = ['КБ', 'МБ', 'ГБ', 'ТБ'];
  let v = b / 1024, i = 0;
  while (v >= 1024 && i < u.length - 1) { v /= 1024; i++; }
  return `${v.toFixed(1)} ${u[i]}`;
};

const fmtEta = (sec: number | null) => {
  if (sec === null) return 'Расчёт времени...';
  if (sec < 60) return `Осталось ~${sec} сек`;
  const m = Math.floor(sec / 60), s = sec % 60;
  if (m < 60) return `Осталось ~${m} мин ${s} сек`;
  const h = Math.floor(m / 60);
  return `Осталось ~${h} ч ${m % 60} мин`;
};

interface UploadState {
  fileName: string;
  fileIndex: number;
  totalFiles: number;
  uploadedBytes: number;
  totalBytes: number;
  percent: number;
  etaSeconds: number | null;
}

const extOf = (n: string) => {
  const d = n.lastIndexOf('.');
  return d >= 0 && d < n.length - 1 ? n.slice(d + 1, d + 6).toUpperCase() : 'FILE';
};

function catOf(f: FileItem): Exclude<FileCategory, 'all'> {
  const ct = (f.contentType || '').toLowerCase(), n = f.fileName.toLowerCase();
  if (ct.startsWith('image/') || /\.(png|jpe?g|gif|webp|svg|bmp|ico|avif|heic)$/.test(n)) return 'image';
  if (ct.startsWith('video/') || /\.(mp4|webm|mov|mkv|avi|m4v)$/.test(n)) return 'video';
  if (ct.startsWith('audio/') || /\.(mp3|wav|ogg|m4a|flac|aac|opus)$/.test(n)) return 'audio';
  return 'document';
}

function CatIcon({ cat, size = 17 }: { cat: FileCategory; size?: number }) {
  if (cat === 'image') return <ImageIcon size={size} className="cat-image" />;
  if (cat === 'video') return <Film size={size} className="cat-video" />;
  if (cat === 'audio') return <Music size={size} className="cat-audio" />;
  if (cat === 'document') return <FileText size={size} className="cat-document" />;
  return <FolderOpen size={size} className="cat-all" />;
}

export default function App() {
  const [user, setUser] = useState<User | null>(null);
  const [booting, setBooting] = useState(true);
  const [authMode, setAuthMode] = useState<'login' | 'register'>('login');
  const [authForm, setAuthForm] = useState({ username: '', email: '', password: '', telegram: '' });

  const [files, setFiles] = useState<FileItem[]>([]);
  const [folders, setFolders] = useState<FolderItem[]>([]);
  const [currentFolderId, setCurrentFolderId] = useState<string | null>(null);
  const [stats, setStats] = useState<StorageStats | null>(null);
  const [tariffs, setTariffs] = useState<Tariff[]>([]);
  const [profile, setProfile] = useState({ username: '', telegramUsername: '' });

  const [tab, setTab] = useState<'files' | 'profile'>('files');
  const [cat, setCat] = useState<FileCategory>('all');
  const [search, setSearch] = useState('');
  const [busy, setBusy] = useState(false);
  const [upload, setUpload] = useState<UploadState | null>(null);
  const fileInput = useRef<HTMLInputElement>(null);
  const [dragOver, setDragOver] = useState(false);
  const [dropTargetId, setDropTargetId] = useState<string | null | undefined>(undefined);
  const [preview, setPreview] = useState<FileItem | null>(null);
  const [previewText, setPreviewText] = useState<string | null>(null);
  const [folderModal, setFolderModal] = useState<{ mode: 'create' | 'rename'; folder?: FolderItem; value: string } | null>(null);
  const [moveModal, setMoveModal] = useState<{ kind: 'file'; item: FileItem } | { kind: 'folder'; item: FolderItem } | null>(null);
  const [checkout, setCheckout] = useState<{
    tariff: Tariff;
    period: 'month' | 'year';
    method: 'card' | 'sbp' | 'yoomoney';
    cardNumber: string;
    expiry: string;
    cvc: string;
    autoRenew: boolean;
    step: 'form' | 'paying' | 'done';
  } | null>(null);
  const [theme, setTheme] = useState<'light' | 'dark'>(() =>
    localStorage.getItem('hsse_cloud_theme') === 'dark' ? 'dark' : 'light',
  );
  const [toast, setToast] = useState<{ type: 'ok' | 'err'; text: string } | null>(null);

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    localStorage.setItem('hsse_cloud_theme', theme);
  }, [theme]);

  const notify = useCallback((type: 'ok' | 'err', text: string) => {
    setToast({ type, text });
    window.setTimeout(() => setToast(null), 3500);
  }, []);

  const syncUser = useCallback((u: User) => {
    setUser(u);
    setProfile({
      username: u.username,
      telegramUsername: u.telegramUsername || '',
    });
  }, []);

  const refresh = useCallback(async () => {
    setBusy(true);
    try {
      const [f, fl, s, t] = await Promise.all([
        api.listFiles(),
        api.listFolders(),
        api.getStorageStats(),
        api.getTariffs(),
      ]);
      setFiles(f); setFolders(fl); setStats(s); setTariffs(t);
    } catch (e) {
      notify('err', e instanceof Error ? e.message : 'Ошибка загрузки');
    } finally {
      setBusy(false);
    }
  }, [notify]);

  useEffect(() => {
    if (currentFolderId && !folders.some((f) => f.id === currentFolderId)) {
      setCurrentFolderId(null);
    }
  }, [currentFolderId, folders]);

  useEffect(() => {
    if (!getSessionToken()) { setBooting(false); return; }
    api.me()
      .then((u) => { syncUser(u); return refresh(); })
      .catch(() => setSessionToken(null))
      .finally(() => setBooting(false));
  }, [refresh, syncUser]);

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') {
        setPreview(null);
        setFolderModal(null);
        setMoveModal(null);
        setCheckout((cur) => (cur?.step === 'paying' ? cur : null));
      }
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, []);

  async function onAuth(e: FormEvent) {
    e.preventDefault();
    setBusy(true);
    try {
      const res = authMode === 'login'
        ? await api.login(authForm.email, authForm.password)
        : await api.register({
            username: authForm.username,
            email: authForm.email,
            password: authForm.password,
            telegramUsername: authForm.telegram.trim() || undefined,
          });
      setSessionToken(res.token);
      syncUser(res.user);
      await refresh();
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка авторизации');
    } finally {
      setBusy(false);
    }
  }

  const maxFileBytes = stats?.maxFileBytes ?? ((user?.tariffPrice ?? 0) > 0 ? 5 * 1024 ** 3 : 1024 ** 3);
  const maxFileLabel = stats?.maxFileFormatted ?? ((user?.tariffPrice ?? 0) > 0 ? '5.0 GB' : '1.0 GB');

  async function onUpload(list: FileList | null) {
    if (!list?.length) return;
    const arr = Array.from(list);
    const totalBytes = arr.reduce((sum, f) => sum + f.size, 0);
    const startedAt = Date.now();
    let donePrev = 0;

    const pushProgress = (fileName: string, fileIndex: number, loadedInFile: number) => {
      const uploadedBytes = Math.min(totalBytes, donePrev + loadedInFile);
      const percent = totalBytes > 0 ? Math.min(100, Math.round((uploadedBytes / totalBytes) * 100)) : 100;
      const elapsedSec = (Date.now() - startedAt) / 1000;
      const speed = elapsedSec >= 0.35 && uploadedBytes > 0 ? uploadedBytes / elapsedSec : 0;
      const etaSeconds = speed > 0 && uploadedBytes < totalBytes
        ? Math.max(1, Math.ceil((totalBytes - uploadedBytes) / speed))
        : null;
      setUpload({ fileName, fileIndex, totalFiles: arr.length, uploadedBytes, totalBytes, percent, etaSeconds });
    };

    try {
      const targetFolder = cat === 'all' ? currentFolderId : null;
      for (let i = 0; i < arr.length; i++) {
        const f = arr[i];
        pushProgress(f.name, i + 1, 0);
        await api.uploadFile(f, (loaded) => pushProgress(f.name, i + 1, loaded), maxFileBytes, targetFolder);
        donePrev += f.size;
      }
      await refresh();
      notify('ok', arr.length === 1 ? `Загружен: ${arr[0].name}` : `Загружено: ${arr.length}`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка загрузки');
    } finally {
      setUpload(null);
    }
  }

  async function onSubmitFolderModal(e: FormEvent) {
    e.preventDefault();
    if (!folderModal) return;
    const name = folderModal.value.trim();
    if (!name) return;
    setBusy(true);
    try {
      if (folderModal.mode === 'create') {
        await api.createFolder(name, currentFolderId);
        notify('ok', `Папка «${name}» создана`);
      } else if (folderModal.folder) {
        await api.updateFolder(folderModal.folder.id, { name });
        notify('ok', `Переименовано в «${name}»`);
      }
      setFolderModal(null);
      await refresh();
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка операции с папкой');
    } finally {
      setBusy(false);
    }
  }

  async function onDeleteFolder(folder: FolderItem) {
    const subFolders = folders.filter((f) => f.parentId === folder.id).length;
    const subFiles = files.filter((f) => f.folderId === folder.id).length;
    const prompt = subFolders + subFiles > 0
      ? `Удалить папку «${folder.name}» вместе со всем содержимым?`
      : `Удалить папку «${folder.name}»?`;
    if (!window.confirm(prompt)) return;
    setBusy(true);
    try {
      await api.deleteFolder(folder.id);
      if (currentFolderId === folder.id) setCurrentFolderId(folder.parentId);
      await refresh();
      notify('ok', `Папка «${folder.name}» удалена`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка удаления папки');
    } finally {
      setBusy(false);
    }
  }

  async function moveEntry(kind: 'file' | 'folder', id: string, targetFolderId: string | null) {
    if (kind === 'folder' && id === targetFolderId) return;
    try {
      if (kind === 'file') {
        const cur = files.find((f) => f.id === id);
        if ((cur?.folderId ?? null) === targetFolderId) return;
        await api.updateFile(id, { folderId: targetFolderId });
      } else {
        const cur = folders.find((f) => f.id === id);
        if ((cur?.parentId ?? null) === targetFolderId) return;
        await api.updateFolder(id, { parentId: targetFolderId });
      }
      setMoveModal(null);
      await refresh();
      notify('ok', 'Перемещено');
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Не удалось переместить');
    }
  }

  function handleCardDragStart(e: DragEvent, kind: 'file' | 'folder', id: string) {
    e.dataTransfer.effectAllowed = 'move';
    e.dataTransfer.setData('application/x-hsse-move', JSON.stringify({ kind, id }));
  }

  function handleDropOnTarget(e: DragEvent, targetFolderId: string | null) {
    const raw = e.dataTransfer.getData('application/x-hsse-move');
    setDropTargetId(undefined);
    if (!raw) return;
    e.preventDefault();
    e.stopPropagation();
    try {
      const { kind, id } = JSON.parse(raw) as { kind: 'file' | 'folder'; id: string };
      void moveEntry(kind, id, targetFolderId);
    } catch {
      // ignore malformed payload
    }
  }

  async function onOpen(item: FileItem) {
    setPreview(item); setPreviewText(null);
    const ct = (item.contentType || '').toLowerCase();
    if (ct.startsWith('text/') || ct === 'application/json' || TEXT_RE.test(item.fileName)) {
      api.fetchTextPreview(item.id).then(setPreviewText).catch(() => setPreviewText('Не удалось открыть текст.'));
    }
  }

  async function onDelete(item: FileItem) {
    if (!window.confirm(`Удалить «${item.fileName}»?`)) return;
    try {
      await api.deleteFile(item.id);
      if (preview?.id === item.id) setPreview(null);
      await refresh();
      notify('ok', `Удалён: ${item.fileName}`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка удаления');
    }
  }

  async function onSaveProfile(e: FormEvent) {
    e.preventDefault();
    setBusy(true);
    try {
      syncUser(await api.updateProfile({
        username: profile.username,
        telegramUsername: profile.telegramUsername.trim() || undefined,
      }));
      notify('ok', 'Профиль обновлён');
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Ошибка профиля');
    } finally {
      setBusy(false);
    }
  }

  async function onSwitchTariff(t: Tariff) {
    if (t.price > 0) {
      setCheckout({
        tariff: t,
        period: 'month',
        method: 'card',
        cardNumber: '4276 3800 1234 4242',
        expiry: '12/28',
        cvc: '424',
        autoRenew: true,
        step: 'form',
      });
      return;
    }
    setBusy(true);
    try {
      const res = await api.changeTariff(t.id);
      syncUser(res.user); setStats(res.stats);
      notify('ok', `Тариф «${t.name}» (${t.maxFormatted}) подключён`);
    } catch (err) {
      notify('err', err instanceof Error ? err.message : 'Не удалось сменить тариф');
    } finally {
      setBusy(false);
    }
  }

  async function onConfirmCheckout(e: FormEvent) {
    e.preventDefault();
    if (!checkout) return;
    setCheckout((cur) => (cur ? { ...cur, step: 'paying' } : null));
    try {
      await new Promise((r) => window.setTimeout(r, 650));
      const res = await api.changeTariff(checkout.tariff.id);
      syncUser(res.user); setStats(res.stats);
      setCheckout((cur) => (cur ? { ...cur, step: 'done' } : null));
      notify('ok', `Тариф «${checkout.tariff.name}» (${checkout.tariff.maxFormatted}) подключён`);
    } catch (err) {
      setCheckout((cur) => (cur ? { ...cur, step: 'form' } : null));
      notify('err', err instanceof Error ? err.message : 'Не удалось оплатить и сменить тариф');
    }
  }

  const folderMap = useMemo(() => new Map(folders.map((f) => [f.id, f])), [folders]);

  const breadcrumbs = useMemo(() => {
    const trail: FolderItem[] = [];
    const seen = new Set<string>();
    let cur = currentFolderId;
    while (cur && !seen.has(cur)) {
      seen.add(cur);
      const item = folderMap.get(cur);
      if (!item) break;
      trail.unshift(item);
      cur = item.parentId;
    }
    return trail;
  }, [currentFolderId, folderMap]);

  const visibleFolders = useMemo(() => {
    if (cat !== 'all') return [];
    const q = search.trim().toLowerCase();
    return q
      ? folders.filter((f) => f.name.toLowerCase().includes(q))
      : folders.filter((f) => (f.parentId ?? null) === currentFolderId);
  }, [folders, cat, search, currentFolderId]);

  const visible = useMemo(() => {
    const q = search.trim().toLowerCase();
    return files.filter((f) => {
      if (cat !== 'all' && catOf(f) !== cat) return false;
      if (q) return f.fileName.toLowerCase().includes(q);
      if (cat === 'all') return (f.folderId ?? null) === currentFolderId;
      return true;
    });
  }, [files, cat, search, currentFolderId]);

  const moveTargets = useMemo(() => {
    if (!moveModal) return [];
    const excluded = new Set<string>();
    if (moveModal.kind === 'folder') {
      const stack = [moveModal.item.id];
      while (stack.length > 0) {
        const cur = stack.pop()!;
        excluded.add(cur);
        for (const f of folders) {
          if (f.parentId === cur && !excluded.has(f.id)) stack.push(f.id);
        }
      }
    }
    const list: { id: string; name: string; depth: number }[] = [];
    const walk = (parentId: string | null, depth: number) => {
      for (const f of folders) {
        if ((f.parentId ?? null) === parentId && !excluded.has(f.id)) {
          list.push({ id: f.id, name: f.name, depth });
          walk(f.id, depth + 1);
        }
      }
    };
    walk(null, 0);
    return list;
  }, [moveModal, folders]);

  const folderSummary = (folderId: string) => {
    const subF = folders.filter((x) => x.parentId === folderId).length;
    const subFiles = files.filter((x) => x.folderId === folderId).length;
    if (subF === 0 && subFiles === 0) return 'Пустая папка';
    const parts: string[] = [];
    if (subF > 0) parts.push(`${subF} пап.`);
    if (subFiles > 0) parts.push(`${subFiles} файл.`);
    return parts.join(' · ');
  };

  if (booting) return <div className="center-screen"><div className="spinner" /></div>;

  return (
    <div className="app">
      {toast && <div className={`toast toast-${toast.type}`}>{toast.text}</div>}

      {!user ? (
        <main className="center-screen">
          <div className="auth-card">
            <div className="row-between">
              <div className="brand"><span className="brand-badge"><Cloud size={18} /></span><span>HSSE Диск</span></div>
              <button
                type="button"
                className="icon-btn"
                title={theme === 'dark' ? 'Светлая тема' : 'Тёмная тема'}
                onClick={() => setTheme(theme === 'dark' ? 'light' : 'dark')}
              >
                {theme === 'dark' ? <Sun size={16} /> : <Moon size={16} />}
              </button>
            </div>

            <div className="tabs">
              <button type="button" className={authMode === 'login' ? 'active' : ''} onClick={() => setAuthMode('login')}>Вход</button>
              <button type="button" className={authMode === 'register' ? 'active' : ''} onClick={() => setAuthMode('register')}>Регистрация</button>
            </div>

            <form onSubmit={onAuth} className="stack">
              {authMode === 'register' && (
                <input className="input" required minLength={3} placeholder="Имя пользователя" value={authForm.username} onChange={(e) => setAuthForm({ ...authForm, username: e.target.value })} />
              )}
              <input className="input" type="email" required placeholder="Email" value={authForm.email} onChange={(e) => setAuthForm({ ...authForm, email: e.target.value })} />
              <input className="input" type="password" required minLength={6} placeholder="Пароль (от 6 символов)" value={authForm.password} onChange={(e) => setAuthForm({ ...authForm, password: e.target.value })} />
              {authMode === 'register' && (
                <input className="input" placeholder="Telegram (@username, необязательно)" value={authForm.telegram} onChange={(e) => setAuthForm({ ...authForm, telegram: e.target.value })} />
              )}
              <button className="btn btn-primary" disabled={busy}>
                {busy ? 'Подождите...' : authMode === 'login' ? 'Войти' : 'Создать аккаунт'}
              </button>
            </form>
          </div>
        </main>
      ) : (
        <div
          className="drive-layout"
          onDragOver={(e) => {
            if (Array.from(e.dataTransfer.types).includes('Files')) {
              e.preventDefault();
              setDragOver(true);
            }
          }}
          onDragLeave={(e) => { if (e.currentTarget === e.target) setDragOver(false); }}
          onDrop={(e: DragEvent<HTMLDivElement>) => {
            if (!e.dataTransfer.files || e.dataTransfer.files.length === 0) return;
            e.preventDefault();
            setDragOver(false);
            void onUpload(e.dataTransfer.files);
          }}
        >
          {dragOver && <div className="drop-overlay"><div className="drop-box"><Upload size={34} /><p>Отпустите файлы до {maxFileLabel}</p></div></div>}

          <aside className={`sidebar ${tab === 'profile' ? 'sidebar-profile' : ''}`}>
            <div className="brand"><span className="brand-badge"><Cloud size={18} /></span><span>HSSE Диск</span></div>

            <div className="sidebar-actions">
              <button
                type="button"
                className="btn btn-primary full-w"
                disabled={upload !== null}
                onClick={() => fileInput.current?.click()}
              >
                <Upload size={16} />
                <span>{upload ? `Загрузка ${upload.percent}%` : 'Загрузить файл'}</span>
              </button>
              <input ref={fileInput} type="file" multiple hidden disabled={upload !== null} onChange={(e: ChangeEvent<HTMLInputElement>) => { void onUpload(e.target.files); e.target.value = ''; }} />
              <button
                type="button"
                className="btn btn-outline full-w"
                onClick={() => {
                  setTab('files');
                  setCat('all');
                  setFolderModal({ mode: 'create', value: '' });
                }}
              >
                <FolderPlus size={16} />
                <span>Создать папку</span>
              </button>
            </div>

            <nav className="nav" aria-label="Разделы диска">
              {CATEGORIES.map((c) => (
                <button
                  key={c.id}
                  className={`nav-item ${tab === 'files' && cat === c.id ? 'active' : ''}`}
                  aria-current={tab === 'files' && cat === c.id ? 'true' : undefined}
                  onClick={() => {
                    setTab('files');
                    setCat(c.id);
                    if (c.id === 'all') setCurrentFolderId(null);
                  }}
                >
                  <CatIcon cat={c.id} size={16} /><span>{c.label}</span>
                </button>
              ))}
              <div className="nav-sep" />
              <button className={`nav-item ${tab === 'profile' ? 'active' : ''}`} aria-current={tab === 'profile' ? 'true' : undefined} onClick={() => setTab('profile')}>
                <UserIcon size={16} className="cat-profile" /><span>Профиль и тариф</span>
              </button>
            </nav>

            <div className="quota-box">
              <div className="row-between quota-head">
                <span className="row-gap"><HardDrive size={14} /> Хранилище</span>
                <span className="tariff-pill">{stats?.tariffName ?? user.tariffName ?? 'Free'}</span>
              </div>
              <div className="quota-track"><div className="quota-fill" style={{ width: `${Math.min(100, stats?.usagePercent ?? 0)}%` }} /></div>
              <div className="quota-meta"><strong>{stats?.usedFormatted ?? '0 B'}</strong> из {stats?.maxFormatted ?? '5.0 GB'} ({(stats?.usagePercent ?? 0).toFixed(1)}%)</div>
            </div>
          </aside>

          <main className="main">
            <header className="topbar">
              {tab === 'files' ? (
                <div className="search-box">
                  <Search size={16} />
                  <input type="search" aria-label="Поиск файлов" value={search} onChange={(e) => setSearch(e.target.value)} placeholder="Поиск файлов..." />
                  {search && <button className="clear-btn" aria-label="Очистить поиск" onClick={() => setSearch('')}><X size={14} /></button>}
                </div>
              ) : <h2 className="page-title">Профиль и тарифы</h2>}

              <div className="row-gap topbar-actions">
                <button
                  type="button"
                  className="icon-btn"
                  title={theme === 'dark' ? 'Светлая тема' : 'Тёмная тема'}
                  onClick={() => setTheme(theme === 'dark' ? 'light' : 'dark')}
                >
                  {theme === 'dark' ? <Sun size={16} /> : <Moon size={16} />}
                </button>
                <button className="icon-btn" onClick={() => void refresh()} title="Обновить"><RefreshCw size={16} className={busy ? 'spin' : ''} /></button>
                <div className="user-pill">
                  <button className="profile-button" aria-label="Открыть профиль" onClick={() => setTab('profile')}>
                    <span className="avatar">{user.username[0].toUpperCase()}</span>
                    <span className="user-name">{user.username}</span>
                  </button>
                  <button
                    className="icon-btn"
                    onClick={() => {
                      void api.logout().then(() => {
                        setUser(null); setFiles([]); setFolders([]); setCurrentFolderId(null);
                        setStats(null); setPreview(null); setFolderModal(null); setMoveModal(null); setCheckout(null);
                        setTab('files');
                      });
                    }}
                    title="Выйти"
                  >
                    <LogOut size={15} />
                  </button>
                </div>
              </div>
            </header>

            <section className="content">
              {tab === 'files' && cat === 'all' && (
                <div className="folder-bar">
                  <div className="breadcrumbs">
                    <button
                      type="button"
                      className={`crumb-btn ${currentFolderId === null ? 'active' : ''} ${dropTargetId === null ? 'drop-target' : ''}`}
                      onClick={() => { setSearch(''); setCurrentFolderId(null); }}
                      onDragOver={(e) => { if (e.dataTransfer.types.includes('application/x-hsse-move')) { e.preventDefault(); setDropTargetId(null); } }}
                      onDragLeave={() => setDropTargetId(undefined)}
                      onDrop={(e) => handleDropOnTarget(e, null)}
                    >
                      Все файлы
                    </button>
                    {breadcrumbs.map((b, idx) => {
                      const isLast = idx === breadcrumbs.length - 1;
                      return (
                        <span key={b.id} className="row-gap">
                          <ChevronRight size={14} />
                          <button
                            type="button"
                            className={`crumb-btn ${isLast ? 'active' : ''} ${dropTargetId === b.id ? 'drop-target' : ''}`}
                            onClick={() => { setSearch(''); setCurrentFolderId(b.id); }}
                            onDragOver={(e) => { if (e.dataTransfer.types.includes('application/x-hsse-move')) { e.preventDefault(); setDropTargetId(b.id); } }}
                            onDragLeave={() => setDropTargetId(undefined)}
                            onDrop={(e) => handleDropOnTarget(e, b.id)}
                          >
                            {b.name}
                          </button>
                        </span>
                      );
                    })}
                  </div>
                </div>
              )}

              {tab === 'profile' ? (
                <div className="stack">
                  <form className="panel" onSubmit={onSaveProfile}>
                    <h3>Профиль</h3>
                    <div className="grid-auto">
                      <label className="field"><span>Email</span><input className="input" value={user.email} disabled /></label>
                      <label className="field"><span>Имя</span><input className="input" required minLength={3} value={profile.username} onChange={(e) => setProfile({ ...profile, username: e.target.value })} /></label>
                      <label className="field"><span>Telegram</span><input className="input" placeholder="@username" value={profile.telegramUsername} onChange={(e) => setProfile({ ...profile, telegramUsername: e.target.value })} /></label>
                    </div>
                    <button className="btn btn-primary mt-12" disabled={busy}>Сохранить</button>
                  </form>

                  <div className="panel">
                    <h3>Тарифы</h3>
                    <p className="muted-sm">Занято {stats?.usedFormatted ?? '0 B'} из {stats?.maxFormatted ?? '5.0 GB'}.</p>
                    <div className="grid-auto">
                      {tariffs.map((t) => {
                        const active = user.tariffId === t.id;
                        const fileCap = t.maxFileFormatted ?? (t.price > 0 ? '5.0 GB' : '1.0 GB');
                        return (
                          <div key={t.id} className={`tariff-card ${active ? 'tariff-active' : ''}`}>
                            <div className="row-between"><strong>{t.name}</strong>{active && <span className="tariff-pill">Активен</span>}</div>
                            <div className="price">{t.price} ₽ <span>/ мес</span></div>
                            <div className="cap">{t.maxFormatted}</div>
                            <ul className="feat-list">
                              <li><Check size={14} /> {t.maxFormatted} в S3</li>
                              <li><Check size={14} /> До {t.countUser} польз.</li>
                              <li><Check size={14} /> Файл до {fileCap} и медиаплеер</li>
                            </ul>
                            <button type="button" className={`btn ${active ? 'btn-outline' : 'btn-primary'}`} disabled={active || busy} onClick={() => void onSwitchTariff(t)}>
                              {active ? 'Текущий тариф' : t.price > 0 ? `Подключить за ${t.price} ₽` : 'Перейти на Free'}
                            </button>
                          </div>
                        );
                      })}
                    </div>
                  </div>
                </div>
              ) : visibleFolders.length === 0 && visible.length === 0 ? (
                <div className="empty-box">
                  <FolderOpen size={36} />
                  <p>{search ? 'Ничего не найдено' : (
                    <>
                      <span className="drag-hint">{`Перетащите файлы до ${maxFileLabel}, нажмите «Загрузить файл» или создайте папку.`}</span>
                      <span className="touch-hint">{`Загрузите файл до ${maxFileLabel} или создайте папку.`}</span>
                    </>
                  )}</p>
                </div>
              ) : (
                <div className="file-grid">
                  {visibleFolders.map((folder) => (
                    <article
                      key={folder.id}
                      className={`file-card ${dropTargetId === folder.id ? 'drop-target' : ''}`}
                      draggable
                      onDragStart={(e) => handleCardDragStart(e, 'folder', folder.id)}
                      onDragOver={(e) => {
                        if (e.dataTransfer.types.includes('application/x-hsse-move')) {
                          e.preventDefault();
                          e.stopPropagation();
                          setDropTargetId(folder.id);
                        }
                      }}
                      onDragLeave={() => setDropTargetId(undefined)}
                      onDrop={(e) => handleDropOnTarget(e, folder.id)}
                      onClick={() => { setSearch(''); setCurrentFolderId(folder.id); }}
                    >
                      <div className="card-preview preview-folder">
                        <Folder size={42} strokeWidth={1.7} />
                      </div>
                      <div className="card-info">
                        <button type="button" className="card-title folder-title" title={folder.name}>{folder.name}</button>
                        <div className="card-sub">{folderSummary(folder.id)}</div>
                      </div>
                      <div className="card-actions" onClick={(e) => e.stopPropagation()}>
                        <button className="icon-btn" title="Переименовать" onClick={() => setFolderModal({ mode: 'rename', folder, value: folder.name })}><Pencil size={14} /></button>
                        <button className="icon-btn" title="Переместить" onClick={() => setMoveModal({ kind: 'folder', item: folder })}><FolderInput size={14} /></button>
                        <button className="icon-btn btn-danger" title="Удалить папку" onClick={() => void onDeleteFolder(folder)}><Trash2 size={14} /></button>
                      </div>
                    </article>
                  ))}
                  {visible.map((item) => {
                    const c = catOf(item), url = api.getStreamUrl(item.id), media = c === 'video' || c === 'audio';
                    const folderName = item.folderId ? folderMap.get(item.folderId)?.name : null;
                    const showFolderHint = (cat !== 'all' || search.trim() !== '') && folderName;
                    return (
                      <article
                        key={item.id}
                        className="file-card"
                        draggable
                        onDragStart={(e) => handleCardDragStart(e, 'file', item.id)}
                        onClick={() => void onOpen(item)}
                      >
                        <div className={`card-preview preview-${c}`}>
                          {c === 'image' ? <img src={url} alt={item.fileName} loading="lazy" /> : (
                            <div className="file-sheet"><CatIcon cat={c} size={26} /><span className={`ext-badge badge-${c}`}>{extOf(item.fileName)}</span></div>
                          )}
                          {media && <span className={`play-badge cat-${c}`}><Play size={14} /></span>}
                        </div>
                        <div className="card-info">
                          <div className="card-title" title={item.fileName}>{item.fileName}</div>
                          <div className="card-sub">
                            {fmtBytes(item.sizeByte)} · {showFolderHint ? `📁 ${folderName}` : new Date(item.createdAt).toLocaleDateString('ru-RU')}
                          </div>
                        </div>
                        <div className="card-actions" onClick={(e) => e.stopPropagation()}>
                          <button className="icon-btn" title="Открыть" onClick={() => void onOpen(item)}>{media ? <Play size={14} /> : <Eye size={14} />}</button>
                          <button className="icon-btn" title="Переместить в папку" onClick={() => setMoveModal({ kind: 'file', item })}><FolderInput size={14} /></button>
                          <a className="icon-btn" title="Скачать" href={url} download={item.fileName}><Download size={14} /></a>
                          <button className="icon-btn btn-danger" title="Удалить" onClick={() => void onDelete(item)}><Trash2 size={14} /></button>
                        </div>
                      </article>
                    );
                  })}
                </div>
              )}
            </section>
          </main>
        </div>
      )}

      {upload && (
        <div className="upload-panel">
          <div className="row-between">
            <strong className="upload-name" title={upload.fileName}>
              {upload.totalFiles > 1 ? `Загрузка (${upload.fileIndex}/${upload.totalFiles}): ` : 'Загрузка: '}
              {upload.fileName}
            </strong>
            <span className="upload-pct">{upload.percent}%</span>
          </div>
          <div className="quota-track">
            <div className="quota-fill" style={{ width: `${upload.percent}%` }} />
          </div>
          <div className="row-between muted-xs">
            <span>{fmtBytes(upload.uploadedBytes)} из {fmtBytes(upload.totalBytes)}</span>
            <span>{fmtEta(upload.etaSeconds)}</span>
          </div>
        </div>
      )}

      {folderModal && (
        <div className="modal-backdrop" onClick={() => setFolderModal(null)}>
          <div className="modal modal-sm" onClick={(e) => e.stopPropagation()}>
            <div className="modal-head">
              <strong>{folderModal.mode === 'create' ? 'Новая папка' : 'Переименовать папку'}</strong>
              <button className="icon-btn" aria-label="Закрыть" onClick={() => setFolderModal(null)}><X size={18} /></button>
            </div>
            <form className="modal-body stack" onSubmit={onSubmitFolderModal}>
              <input
                className="input"
                autoFocus
                required
                maxLength={255}
                placeholder="Название папки"
                value={folderModal.value}
                onChange={(e) => setFolderModal({ ...folderModal, value: e.target.value })}
              />
              <div className="row-between full-w">
                <button type="button" className="btn btn-outline" onClick={() => setFolderModal(null)}>Отмена</button>
                <button className="btn btn-primary" disabled={busy}>
                  {folderModal.mode === 'create' ? 'Создать' : 'Сохранить'}
                </button>
              </div>
            </form>
          </div>
        </div>
      )}

      {moveModal && (
        <div className="modal-backdrop" onClick={() => setMoveModal(null)}>
          <div className="modal modal-sm" onClick={(e) => e.stopPropagation()}>
            <div className="modal-head">
              <strong>Переместить: {moveModal.kind === 'file' ? moveModal.item.fileName : moveModal.item.name}</strong>
              <button className="icon-btn" aria-label="Закрыть" onClick={() => setMoveModal(null)}><X size={18} /></button>
            </div>
            <div className="modal-body">
              <div className="move-list">
                <button
                  type="button"
                  className={`move-opt ${((moveModal.kind === 'file' ? moveModal.item.folderId : moveModal.item.parentId) ?? null) === null ? 'active' : ''}`}
                  onClick={() => void moveEntry(moveModal.kind, moveModal.item.id, null)}
                >
                  <FolderOpen size={15} /> Корневая папка (Все файлы)
                </button>
                {moveTargets.map((t) => {
                  const isCurrent = ((moveModal.kind === 'file' ? moveModal.item.folderId : moveModal.item.parentId) ?? null) === t.id;
                  return (
                    <button
                      key={t.id}
                      type="button"
                      className={`move-opt ${isCurrent ? 'active' : ''}`}
                      style={{ paddingLeft: `min(${12 + t.depth * 18}px, 25%)` }}
                      onClick={() => void moveEntry(moveModal.kind, moveModal.item.id, t.id)}
                    >
                      <Folder size={15} /> {t.name}
                    </button>
                  );
                })}
              </div>
            </div>
          </div>
        </div>
      )}

      {checkout && (
        <div className="modal-backdrop" onClick={() => { if (checkout.step !== 'paying') setCheckout(null); }}>
          <div className="modal modal-checkout" onClick={(e) => e.stopPropagation()}>
            <div className="modal-head">
              <strong>
                {checkout.step === 'done'
                  ? 'Подписка оформлена'
                  : `Оформление тарифа «${checkout.tariff.name}»`}
              </strong>
              {checkout.step !== 'paying' && (
                <button className="icon-btn" aria-label="Закрыть" onClick={() => setCheckout(null)}><X size={18} /></button>
              )}
            </div>

            {checkout.step === 'done' ? (
              <div className="checkout-body">
                <div className="checkout-done">
                  <div className="done-badge"><Check size={24} /></div>
                  <strong>Тариф «{checkout.tariff.name}» ({checkout.tariff.maxFormatted}) активирован</strong>
                  <p className="muted-sm">
                    Квота хранилища и лимит файла до {checkout.tariff.maxFileFormatted ?? '5.0 GB'} уже применены к вашему аккаунту.
                  </p>
                  <button type="button" className="btn btn-primary" onClick={() => setCheckout(null)}>
                    Готово
                  </button>
                </div>
              </div>
            ) : (
              <form className="checkout-body" onSubmit={onConfirmCheckout}>
                {(() => {
                  const monthPrice = checkout.tariff.price;
                  const yearTotal = Math.round(monthPrice * 12 * 0.8);
                  const total = checkout.period === 'year' ? yearTotal : monthPrice;
                  const nextDate = new Date();
                  if (checkout.period === 'year') nextDate.setFullYear(nextDate.getFullYear() + 1);
                  else nextDate.setMonth(nextDate.getMonth() + 1);
                  return (
                    <>
                      <div className="billing-switch">
                        <button
                          type="button"
                          className={`billing-opt ${checkout.period === 'month' ? 'active' : ''}`}
                          onClick={() => setCheckout({ ...checkout, period: 'month' })}
                        >
                          <strong>Ежемесячно</strong>
                          <span className="muted-xs">{monthPrice} ₽ / мес</span>
                        </button>
                        <button
                          type="button"
                          className={`billing-opt ${checkout.period === 'year' ? 'active' : ''}`}
                          onClick={() => setCheckout({ ...checkout, period: 'year' })}
                        >
                          <strong>На год <span className="save-badge">−20%</span></strong>
                          <span className="muted-xs">{yearTotal} ₽ / год ({Math.round(yearTotal / 12)} ₽/мес)</span>
                        </button>
                      </div>

                      <div className="summary-box">
                        <div className="row-between"><span>Хранилище S3</span><strong>{checkout.tariff.maxFormatted}</strong></div>
                        <div className="row-between"><span>Макс. размер файла</span><strong>до {checkout.tariff.maxFileFormatted ?? '5.0 GB'}</strong></div>
                        <div className="row-between"><span>Пользователей в тарифе</span><strong>до {checkout.tariff.countUser}</strong></div>
                        <div className="row-between"><span>Следующее списание</span><span>{nextDate.toLocaleDateString('ru-RU')}</span></div>
                        <div className="row-between summary-total">
                          <span>Итого к оплате</span>
                          <span>{total} ₽</span>
                        </div>
                      </div>

                      <div className="pay-tabs">
                        <button
                          type="button"
                          className={`pay-tab ${checkout.method === 'card' ? 'active' : ''}`}
                          onClick={() => setCheckout({ ...checkout, method: 'card' })}
                        >
                          <CreditCard size={15} /> Карта
                        </button>
                        <button
                          type="button"
                          className={`pay-tab ${checkout.method === 'sbp' ? 'active' : ''}`}
                          onClick={() => setCheckout({ ...checkout, method: 'sbp' })}
                        >
                          <QrCode size={15} /> СБП
                        </button>
                        <button
                          type="button"
                          className={`pay-tab ${checkout.method === 'yoomoney' ? 'active' : ''}`}
                          onClick={() => setCheckout({ ...checkout, method: 'yoomoney' })}
                        >
                          <Wallet size={15} /> ЮMoney
                        </button>
                      </div>

                      {checkout.method === 'card' && (
                        <div className="stack">
                          <label className="field">
                            <span>Номер карты</span>
                            <input
                              className="input"
                              required
                              placeholder="0000 0000 0000 0000"
                              value={checkout.cardNumber}
                              onChange={(e) => setCheckout({ ...checkout, cardNumber: e.target.value })}
                            />
                          </label>
                          <div className="card-row">
                            <label className="field">
                              <span>Срок действия</span>
                              <input
                                className="input"
                                required
                                placeholder="ММ/ГГ"
                                value={checkout.expiry}
                                onChange={(e) => setCheckout({ ...checkout, expiry: e.target.value })}
                              />
                            </label>
                            <label className="field">
                              <span>CVC</span>
                              <input
                                className="input"
                                required
                                maxLength={4}
                                placeholder="000"
                                value={checkout.cvc}
                                onChange={(e) => setCheckout({ ...checkout, cvc: e.target.value })}
                              />
                            </label>
                          </div>
                        </div>
                      )}

                      {checkout.method === 'sbp' && (
                        <div className="sbp-box">
                          <div className="qr-stub"><QrCode size={28} /></div>
                          <div>
                            <strong style={{ color: 'var(--text)' }}>Оплата по СБП без комиссии</strong>
                            <div>Нажмите кнопку ниже для мгновенного тестового подтверждения платежа на {total} ₽.</div>
                          </div>
                        </div>
                      )}

                      {checkout.method === 'yoomoney' && (
                        <div className="sbp-box">
                          <div className="qr-stub"><Wallet size={26} /></div>
                          <div>
                            <strong style={{ color: 'var(--text)' }}>Кошелёк ЮMoney</strong>
                            <div>Чек об оплате будет сформирован для аккаунта {user?.email}.</div>
                          </div>
                        </div>
                      )}

                      <label className="check-line">
                        <input
                          type="checkbox"
                          checked={checkout.autoRenew}
                          onChange={(e) => setCheckout({ ...checkout, autoRenew: e.target.checked })}
                        />
                        <span>Включить автопродление (можно отключить в любой момент)</span>
                      </label>

                      <button type="submit" className="btn btn-primary full-w" disabled={checkout.step === 'paying'}>
                        <ShieldCheck size={16} />
                        <span>{checkout.step === 'paying' ? 'Обработка платежа...' : `Оплатить ${total} ₽`}</span>
                      </button>

                      <p className="mock-hint">Тестовая (mock) заглушка оплаты: реальные деньги не списываются, тариф переключается сразу.</p>
                    </>
                  );
                })()}
              </form>
            )}
          </div>
        </div>
      )}

      {preview && (
        <div className="modal-backdrop" onClick={() => setPreview(null)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <div className="modal-head">
              <strong>{preview.fileName}</strong>
              <div className="row-gap">
                <a className="btn btn-outline" href={api.getStreamUrl(preview.id)} download={preview.fileName}><Download size={14} /> Скачать</a>
                <button className="icon-btn" aria-label="Закрыть" onClick={() => setPreview(null)}><X size={18} /></button>
              </div>
            </div>
            <div className="modal-body">
              {catOf(preview) === 'image' && <img src={api.getStreamUrl(preview.id)} alt={preview.fileName} className="media-el" />}
              {catOf(preview) === 'video' && <video src={api.getStreamUrl(preview.id)} controls autoPlay playsInline className="media-el" />}
              {catOf(preview) === 'audio' && <audio src={api.getStreamUrl(preview.id)} controls autoPlay className="full-w" />}
              {catOf(preview) === 'document' && (
                previewText !== null ? <pre className="text-preview">{previewText}</pre>
                : (preview.contentType || '').includes('pdf') ? <iframe src={api.getStreamUrl(preview.id)} title={preview.fileName} className="pdf-el" />
                : <div className="doc-fallback"><FileText size={36} /><p>Предпросмотр недоступен — нажмите «Скачать».</p></div>
              )}
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
