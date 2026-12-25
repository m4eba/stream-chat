/**
 * Common types and interfaces used throughout the API proxy
 */

export interface OAuthState {
  state: string;
  platform: 'twitch' | 'kick';
  timestamp: number;
  codeVerifier?: string; // For Kick PKCE
}

export interface TokenData {
  access_token: string;
  refresh_token?: string;
  expires_in: number;
}

export interface UserInfo {
  user_id: string;
  login: string;
  display_name: string;
  profile_image_url: string;
}

export interface AuthResult extends UserInfo, TokenData {}

export interface OAuthSession {
  state: string;
  platform: 'twitch' | 'kick';
  timestamp: number;
  appPort: number; // Loopback port of the app that wants to log in
  codeVerifier?: string;
}

export type Platform = 'twitch' | 'kick';

export interface ErrorResponse {
  error: string;
  message: string;
  statusCode: number;
  timestamp: string;
}

export interface SuccessResponse<T> {
  data: T;
  timestamp: string;
}
