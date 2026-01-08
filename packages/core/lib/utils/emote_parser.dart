import '../models/chat_message.dart';
import '../models/emote.dart';

class EmoteParser {
  final Map<String, Emote> emoteMap;

  EmoteParser(this.emoteMap);

  List<MessageFragment> parseMessage(
    String content, {
    List<TwitchEmotePosition>? twitchEmotePositions,
  }) {
    if (content.isEmpty) {
      return [];
    }

    final fragments = <MessageFragment>[];

    if (twitchEmotePositions != null && twitchEmotePositions.isNotEmpty) {
      fragments.addAll(_parseWithTwitchPositions(content, twitchEmotePositions));
    } else {
      fragments.addAll(_parseWithEmoteMap(content));
    }

    return _mergeAdjacentTextFragments(fragments);
  }

  List<MessageFragment> _parseWithTwitchPositions(
    String content,
    List<TwitchEmotePosition> positions,
  ) {
    final sortedPositions = List<TwitchEmotePosition>.from(positions)
      ..sort((a, b) => a.startIndex.compareTo(b.startIndex));

    final fragments = <MessageFragment>[];
    var currentIndex = 0;

    for (final position in sortedPositions) {
      if (position.startIndex > currentIndex) {
        final textBefore = content.substring(currentIndex, position.startIndex);
        fragments.addAll(_parseWithEmoteMap(textBefore));
      }

      final emoteText = content.substring(position.startIndex, position.endIndex + 1);
      fragments.add(MessageFragment.emote(
        text: emoteText,
        emote: position.emote,
      ));

      currentIndex = position.endIndex + 1;
    }

    if (currentIndex < content.length) {
      final remainingText = content.substring(currentIndex);
      fragments.addAll(_parseWithEmoteMap(remainingText));
    }

    return fragments;
  }

  List<MessageFragment> _parseWithEmoteMap(String content) {
    final fragments = <MessageFragment>[];
    final words = content.split(' ');
    final buffer = StringBuffer();

    for (var i = 0; i < words.length; i++) {
      final word = words[i];

      if (emoteMap.containsKey(word)) {
        if (buffer.isNotEmpty) {
          fragments.add(MessageFragment.text(text: buffer.toString()));
          buffer.clear();
        }

        fragments.add(MessageFragment.emote(
          text: word,
          emote: emoteMap[word]!,
        ));

        if (i < words.length - 1) {
          buffer.write(' ');
        }
      } else if (word.startsWith('@') && word.length > 1) {
        if (buffer.isNotEmpty) {
          fragments.add(MessageFragment.text(text: buffer.toString()));
          buffer.clear();
        }

        final username = word.substring(1);
        fragments.add(MessageFragment.mention(
          text: word,
          userId: username,
          username: username,
        ));

        if (i < words.length - 1) {
          buffer.write(' ');
        }
      } else if (_isUrl(word)) {
        if (buffer.isNotEmpty) {
          fragments.add(MessageFragment.text(text: buffer.toString()));
          buffer.clear();
        }

        fragments.add(MessageFragment.link(
          text: word,
          url: word.startsWith('http') ? word : 'https://$word',
        ));

        if (i < words.length - 1) {
          buffer.write(' ');
        }
      } else {
        if (buffer.isNotEmpty || i > 0) {
          buffer.write(' ');
        }
        buffer.write(word);
      }
    }

    if (buffer.isNotEmpty) {
      fragments.add(MessageFragment.text(text: buffer.toString()));
    }

    return fragments;
  }

  List<MessageFragment> _mergeAdjacentTextFragments(List<MessageFragment> fragments) {
    if (fragments.length <= 1) return fragments;

    final merged = <MessageFragment>[];
    final textBuffer = StringBuffer();

    for (final fragment in fragments) {
      fragment.when(
        text: (text) => textBuffer.write(text),
        emote: (text, emote) {
          if (textBuffer.isNotEmpty) {
            merged.add(MessageFragment.text(text: textBuffer.toString()));
            textBuffer.clear();
          }
          merged.add(fragment);
        },
        mention: (text, userId, username) {
          if (textBuffer.isNotEmpty) {
            merged.add(MessageFragment.text(text: textBuffer.toString()));
            textBuffer.clear();
          }
          merged.add(fragment);
        },
        link: (text, url) {
          if (textBuffer.isNotEmpty) {
            merged.add(MessageFragment.text(text: textBuffer.toString()));
            textBuffer.clear();
          }
          merged.add(fragment);
        },
      );
    }

    if (textBuffer.isNotEmpty) {
      merged.add(MessageFragment.text(text: textBuffer.toString()));
    }

    return merged;
  }

  bool _isUrl(String text) {
    if (text.startsWith('http://') || text.startsWith('https://')) {
      return true;
    }

    final urlPattern = RegExp(
      r'^(?:[\w-]+\.)+[a-zA-Z]{2,}(?:[/?#]\S*)?$',
      caseSensitive: false,
    );
    return urlPattern.hasMatch(text);
  }
}

class TwitchEmotePosition {
  final Emote emote;
  final int startIndex;
  final int endIndex;

  const TwitchEmotePosition({
    required this.emote,
    required this.startIndex,
    required this.endIndex,
  });
}
