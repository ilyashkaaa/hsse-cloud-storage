import { AuthResponse, FileItem, FolderItem, StorageStats, Tariff, User } from './types';

const TOKEN_KEY = 'hsse_cloud_token';
const MULTIPART_THRESHOLD = 10 * 1024 * 1024; // 10 MiB

export const MAX_FILE_SIZE_BYTES = 5 * 1024 * 1024 * 1024; // 5 GiB

export function getApiBaseUrl(): string {
  const configured = import.meta.env.VITE_API_URL?.trim();
  if (configured) {
    return configured.replace(/\/+$/, '');
  }
  if (typeof window !== 'undefined') {
    const { protocol, hostname } = window.location;
    if (protocol === 'http:' && hostname && hostname !== 'localhost' && hostname !== '127.0.0.1') {
      return `http://${hostname}:8082`;
    }
  }
  return 'http://localhost:8082';
}

export function getSessionToken(): string | null {
  return localStorage.getItem(TOKEN_KEY);
}

export function setSessionToken(token: string | null): void {
  if (token) {
    localStorage.setItem(TOKEN_KEY, token);
  } else {
    localStorage.removeItem(TOKEN_KEY);
  }
}

async function request<T>(path: string, options: RequestInit = {}): Promise<T> {
  const baseUrl = getApiBaseUrl();
  const token = getSessionToken();

  const headers = new Headers(options.headers || {});
  if (!headers.has('Content-Type') && typeof options.body === 'string') {
    headers.set('Content-Type', 'application/json');
  }
  if (token) {
    headers.set('Authorization', `Bearer ${token}`);
  }

  const isBinaryUpload = options.body instanceof Blob;
  const controller = new AbortController();
  const timer = window.setTimeout(
    () => controller.abort(),
    isBinaryUpload ? 120_000 : 15_000,
  );

  let res: Response;
  try {
    res = await fetch(`${baseUrl}${path}`, {
      ...options,
      headers,
      signal: controller.signal,
    });
  } catch (err) {
    if (err instanceof DOMException && err.name === 'AbortError') {
      throw new Error('Сервер не отвечает (превышен таймаут ожидания)');
    }
    throw new Error('Не удалось подключиться к серверу');
  } finally {
    window.clearTimeout(timer);
  }

  if (res.status === 401) {
    setSessionToken(null);
  }

  const text = await res.text();
  let data: unknown = null;
  if (text) {
    try {
      data = JSON.parse(text);
    } catch {
      data = { message: text };
    }
  }

  if (!res.ok) {
    const msg =
      (data as { message?: string })?.message || `Ошибка сервера (HTTP ${res.status})`;
    throw new Error(msg);
  }

  return data as T;
}

function postBinaryWithProgress<T>(
  path: string,
  body: Blob,
  onLoaded: (loadedBytes: number) => void,
): Promise<T> {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', `${getApiBaseUrl()}${path}`);
    xhr.timeout = 120_000;
    const token = getSessionToken();
    if (token) xhr.setRequestHeader('Authorization', `Bearer ${token}`);
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');

    xhr.upload.onprogress = (e) => {
      if (e.lengthComputable) onLoaded(e.loaded);
    };
    xhr.onerror = () => reject(new Error('Не удалось подключиться к серверу'));
    xhr.ontimeout = () => reject(new Error('Сервер не отвечает (превышен таймаут ожидания)'));
    xhr.onload = () => {
      if (xhr.status === 401) setSessionToken(null);
      let data: unknown = null;
      if (xhr.responseText) {
        try {
          data = JSON.parse(xhr.responseText);
        } catch {
          data = { message: xhr.responseText };
        }
      }
      if (xhr.status < 200 || xhr.status >= 300) {
        const msg =
          (data as { message?: string })?.message || `Ошибка сервера (HTTP ${xhr.status})`;
        reject(new Error(msg));
        return;
      }
      onLoaded(body.size);
      resolve(data as T);
    };
    xhr.send(body);
  });
}

export const api = {
  register(payload: {
    username: string;
    email: string;
    password: string;
    phoneNumber?: string;
    telegramUsername?: string;
  }): Promise<AuthResponse> {
    return request('/api/v1/auth/register', {
      method: 'POST',
      body: JSON.stringify(payload),
    });
  },

  login(email: string, password: string): Promise<AuthResponse> {
    return request('/api/v1/auth/login', {
      method: 'POST',
      body: JSON.stringify({ email, password }),
    });
  },

  async logout(): Promise<void> {
    try {
      await request('/api/v1/auth/logout', { method: 'POST' });
    } finally {
      setSessionToken(null);
    }
  },

  me(): Promise<User> {
    return request('/api/v1/auth/me');
  },

  getTariffs(): Promise<Tariff[]> {
    return request('/api/v1/tariffs');
  },

  updateProfile(payload: {
    username: string;
    telegramUsername?: string;
  }): Promise<User> {
    return request('/api/v1/profile', {
      method: 'PUT',
      body: JSON.stringify(payload),
    });
  },

  changeTariff(tariffId: string): Promise<{ user: User; stats: StorageStats }> {
    return request('/api/v1/profile/tariff', {
      method: 'POST',
      body: JSON.stringify({ tariffId }),
    });
  },

  getStorageStats(): Promise<StorageStats> {
    return request('/api/v1/storage/stats');
  },

  listFolders(): Promise<FolderItem[]> {
    return request('/api/v1/folders');
  },

  createFolder(name: string, parentId: string | null): Promise<FolderItem> {
    return request('/api/v1/folders', {
      method: 'POST',
      body: JSON.stringify({ name, parentId }),
    });
  },

  updateFolder(
    folderId: string,
    payload: { name?: string; parentId?: string | null },
  ): Promise<FolderItem> {
    return request(`/api/v1/folders/${folderId}`, {
      method: 'PUT',
      body: JSON.stringify(payload),
    });
  },

  deleteFolder(folderId: string): Promise<{ id: string; status: string; deletedFiles: number }> {
    return request(`/api/v1/folders/${folderId}`, { method: 'DELETE' });
  },

  listFiles(folderId?: string | null): Promise<FileItem[]> {
    if (folderId === undefined) return request('/api/v1/files');
    const q = new URLSearchParams({ folderId: folderId ?? 'root' });
    return request(`/api/v1/files?${q.toString()}`);
  },

  updateFile(
    fileId: string,
    payload: { folderId?: string | null; fileName?: string },
  ): Promise<FileItem> {
    return request(`/api/v1/files/${fileId}`, {
      method: 'PUT',
      body: JSON.stringify(payload),
    });
  },

  async uploadFile(
    file: File,
    onLoadedBytes?: (loadedBytes: number) => void,
    maxFileBytes: number = MAX_FILE_SIZE_BYTES,
    folderId: string | null = null,
  ): Promise<FileItem> {
    if (file.size > maxFileBytes) {
      throw new Error(
        maxFileBytes <= 1024 ** 3
          ? 'На бесплатном тарифе максимальный файл — 1 ГБ (перейдите на Pro для 5 ГБ)'
          : 'Файл превышает максимальный лимит 5 ГБ',
      );
    }

    const contentType = file.type || 'application/octet-stream';
    if (file.size <= MULTIPART_THRESHOLD) {
      const q = new URLSearchParams({
        fileName: file.name,
        contentType,
      });
      if (folderId) q.set('folderId', folderId);
      return postBinaryWithProgress<FileItem>(
        `/api/v1/files/upload?${q.toString()}`,
        file,
        (loaded) => onLoadedBytes?.(loaded),
      );
    }

    const init = await request<{
      fileId: string;
      uploadId: string;
      partSize: number;
    }>('/api/v1/files/multipart/init', {
      method: 'POST',
      body: JSON.stringify({
        fileName: file.name,
        contentType,
        sizeBytes: file.size,
        folderId,
      }),
    });

    const partSize = init.partSize || MULTIPART_THRESHOLD;
    const totalParts = Math.ceil(file.size / partSize);

    for (let partNumber = 1; partNumber <= totalParts; partNumber++) {
      const start = (partNumber - 1) * partSize;
      const end = Math.min(file.size, start + partSize);
      const chunk = file.slice(start, end);

      const q = new URLSearchParams({
        uploadId: init.uploadId,
        partNumber: String(partNumber),
      });
      await postBinaryWithProgress(
        `/api/v1/files/multipart/${init.fileId}/part?${q.toString()}`,
        chunk,
        (loaded) => onLoadedBytes?.(start + loaded),
      );
    }

    const done = await request<FileItem>(
      `/api/v1/files/multipart/${init.fileId}/complete`,
      {
        method: 'POST',
        body: JSON.stringify({ uploadId: init.uploadId }),
      },
    );
    onLoadedBytes?.(file.size);
    return done;
  },

  deleteFile(fileId: string): Promise<{ id: string; status: string }> {
    return request(`/api/v1/files/${fileId}`, { method: 'DELETE' });
  },

  getStreamUrl(fileId: string): string {
    const baseUrl = getApiBaseUrl();
    const token = getSessionToken() || '';
    return `${baseUrl}/api/v1/files/${fileId}/download?token=${encodeURIComponent(token)}`;
  },

  async fetchTextPreview(fileId: string): Promise<string> {
    const res = await fetch(this.getStreamUrl(fileId), {
      headers: { Range: 'bytes=0-262143' },
    });
    if (!res.ok) {
      throw new Error(`Ошибка загрузки текста (${res.status})`);
    }
    return res.text();
  },
};
