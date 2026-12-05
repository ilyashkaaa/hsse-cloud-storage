export interface User {
  id: string;
  username: string;
  email: string;
  phoneNumber: string | null;
  telegramUsername: string | null;
  tariffId: string;
  tariffName?: string;
  tariffPrice?: number;
  maxData?: number;
  countUser?: number;
  createdAt: string;
}

export interface Tariff {
  id: string;
  name: string;
  maxData: number;
  maxFormatted: string;
  maxFileBytes?: number;
  maxFileFormatted?: string;
  price: number;
  countUser: number;
}

export interface AuthResponse {
  token: string;
  expiresAt: string;
  user: User;
}

export interface FolderItem {
  id: string;
  userId: string;
  parentId: string | null;
  name: string;
  createdAt: string;
}

export interface FileItem {
  id: string;
  userId: string;
  folderId: string | null;
  fileName: string;
  contentType: string;
  bucket: string;
  objectKey: string;
  status: string;
  sizeByte: number;
  createdAt: string;
}

export interface StorageStats {
  userId: string;
  tariffId: string;
  tariffName: string;
  tariffPrice: number;
  maxUsers: number;
  usedBytes: number;
  maxBytes: number;
  maxFileBytes?: number;
  maxFileFormatted?: string;
  usedFormatted: string;
  maxFormatted: string;
  usagePercent: number;
  fileCount: number;
  globalUsedBytes: number;
  globalFileCount: number;
}

export type FileCategory = 'all' | 'image' | 'video' | 'audio' | 'document';
