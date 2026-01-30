export interface IRCCommand {
  type: string;
  args: string[];
  tags?: Record<string, string>;
}

export class IRCProtocolHandler {
  parseCommand(line: string): IRCCommand | null {
    line = line.trim();
    if (!line) return null;

    let tags: Record<string, string> = {};
    let remaining = line;

    // Parse tags
    if (line.startsWith('@')) {
      const tagEnd = line.indexOf(' ');
      if (tagEnd === -1) return null;

      const tagString = line.substring(1, tagEnd);
      tags = this.parseTags(tagString);
      remaining = line.substring(tagEnd + 1);
    }

    // Split command and arguments
    const parts = remaining.split(' ');
    if (parts.length === 0) return null;

    const type = parts[0].toUpperCase();
    const args: string[] = [];

    for (let i = 1; i < parts.length; i++) {
      if (parts[i].startsWith(':')) {
        // Everything from : to end is a single argument
        args.push(parts.slice(i).join(' ').substring(1));
        break;
      }
      args.push(parts[i]);
    }

    return { type, args, tags };
  }

  private parseTags(tagString: string): Record<string, string> {
    const tags: Record<string, string> = {};
    const pairs = tagString.split(';');

    for (const pair of pairs) {
      const [key, value] = pair.split('=', 2);
      if (key) {
        tags[key] = value || '';
      }
    }

    return tags;
  }

  handleCommand(line: string, callback: (cmd: IRCCommand) => void): void {
    const cmd = this.parseCommand(line);
    if (cmd) {
      callback(cmd);
    }
  }
}
