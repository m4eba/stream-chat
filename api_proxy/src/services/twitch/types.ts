/**
 * Twitch API types and interfaces
 */

export interface BadgeMap {
  [badgeId: string]: string; // badge_id -> image_url
}

export interface BadgeSet {
  [version: string]: {
    image_url_1x: string;
    image_url_2x: string;
    image_url_4x: string;
    title: string;
    description: string;
    click_action: string;
    click_url: string;
  };
}

export interface TwitchEmote {
  id: string;
  name: string;
  images: {
    url_1x: string;
    url_2x: string;
    url_4x: string;
  };
  format: string[];
  scale: string[];
  theme_mode: string[];
}

export interface TwitchUserEmote extends TwitchEmote {
  owner_name: string; // Empty for emotes that belong to no channel
}

export interface TwitchUser {
  id: string;
  login: string;
  display_name: string;
  type: string;
  broadcaster_type: string;
  description: string;
  profile_image_url: string;
  offline_image_url: string;
  email?: string;
  created_at: string;
}

export interface TwitchStream {
  id: string;
  user_id: string;
  user_login: string;
  user_name: string;
  game_id: string;
  game_name: string;
  type: 'live' | 'offline';
  title: string;
  viewer_count: number;
  started_at: string;
  language: string;
  thumbnail_url: string;
  is_mature: boolean;
}

export interface TwitchVideoPage {
  data: { id: string; [field: string]: unknown }[];
  pagination: { cursor?: string };
}

export interface TwitchAuthToken {
  access_token: string;
  refresh_token: string;
  expires_in: number;
}

export interface TwitchOAuthResponse {
  access_token: string;
  refresh_token: string;
  token_type: string;
  scope: string[];
  expires_in: number;
}
