/**
 * Kick API types and interfaces
 */

export interface KickUser {
  id: number;
  username: string;
  email?: string;
  email_verified_at?: string;
  created_at: string;
  profile_pic: string;
}

export interface KickChannel {
  id: number;
  user_id: number;
  slug: string;
  name: string;
  description?: string;
  subscribe_enabled: boolean;
  emotes_enabled: boolean;
  chatroom: {
    id: number;
    chatable_type: string;
    chatable_id: number;
    created_at: string;
  };
  user: {
    id: number;
    username: string;
    profile_pic: string;
  };
  livestream?: {
    id: number;
    session_title: string;
    is_live: boolean;
    viewer_count: number;
    started_at: string;
    language: string;
    thumbnail_url?: string;
  } | null;
}

export interface KickEmote {
  id: number;
  name: string;
  liked: boolean;
  source: string;
  urls: {
    url_1x: string;
    url_2x: string;
    url_4x: string;
  };
}

export interface KickStream {
  id: number;
  slug: string;
  title: string;
  language: string;
  thumbnail_url: string;
  viewer_count: number;
  is_live: boolean;
  created_at: string;
  user: {
    id: number;
    username: string;
    profile_pic: string;
  };
}

export interface KickAuthToken {
  access_token: string;
  refresh_token?: string;
  expires_in: number;
}

export interface KickOAuthResponse {
  access_token: string;
  refresh_token?: string;
  expires_in: number;
  token_type: string;
}
