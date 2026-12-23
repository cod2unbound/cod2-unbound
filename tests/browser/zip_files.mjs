/** A small archive as the game reads it, with its files stored as they are. */
export function zipSync(files) {
  const parts = [];
  const list = [];
  let offset = 0;
  for (const [name, content] of Object.entries(files)) {
    const [path, data] = [Buffer.from(name), Buffer.from(content)];
    const local = Buffer.alloc(30);
    local.writeUInt32LE(0x04034b50, 0);
    const entry = Buffer.alloc(46);
    entry.writeUInt32LE(0x02014b50, 0);
    for (const [header, at] of [[local, 18], [entry, 20]]) {
      header.writeUInt32LE(data.length, at);
      header.writeUInt32LE(data.length, at + 4);
      header.writeUInt16LE(path.length, at + 8);
    }
    entry.writeUInt32LE(offset, 42);
    parts.push(local, path, data);
    list.push(entry, path);
    offset += local.length + path.length + data.length;
  }
  const directory = Buffer.concat(list);
  const end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0);
  end.writeUInt16LE(list.length / 2, 8);
  end.writeUInt16LE(list.length / 2, 10);
  end.writeUInt32LE(directory.length, 12);
  end.writeUInt32LE(offset, 16);
  return new Uint8Array(Buffer.concat([...parts, directory, end]));
}
