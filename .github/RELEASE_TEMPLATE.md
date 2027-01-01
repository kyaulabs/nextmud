<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/kyaulabs/nextmud/v{{VERSION}}/brand/01-Marks/dark/logo.svg">
    <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/kyaulabs/nextmud/v{{VERSION}}/brand/01-Marks/light/logo.svg">
    <img src="https://raw.githubusercontent.com/kyaulabs/nextmud/v{{VERSION}}/brand/01-Marks/light/logo.svg" width="340" alt="NextMUD">
  </picture>
</h1>

## ✨ Highlights

{{HIGHLIGHTS}}

## 🚀 Features

{{FEATURES}}

## 📦 Downloads

**Source only** · [NextMUD v{{VERSION}}](https://github.com/kyaulabs/nextmud/releases/download/v{{VERSION}}/nextmud-{{VERSION}}.tar.gz) · [SHA256SUMS](https://github.com/kyaulabs/nextmud/releases/download/v{{VERSION}}/SHA256SUMS)

### Verify your download

Save both files above in the same directory. The checksum covers the named archive, not GitHub's automatically generated source snapshots.

```sh
sha256sum --check SHA256SUMS
```

## 🛠️ Installation and upgrade

```sh
tar -xzf nextmud-{{VERSION}}.tar.gz
cd nextmud-{{VERSION}}
```

{{UPGRADE}}

## 📚 Documentation

- [Quick start](https://github.com/kyaulabs/nextmud/blob/v{{VERSION}}/README.md#quick-start)
- [Development plan](https://github.com/kyaulabs/nextmud/blob/v{{VERSION}}/docs/planning/execution-order.md)
- [Compatibility and world pack](https://github.com/kyaulabs/nextmud/blob/v{{VERSION}}/docs/planning/compatibility.md)

## ⚠️ Compatibility and known limitations

{{LIMITATIONS}}

## 🔒 Security and privacy

The signed Git tag `v{{VERSION}}` identifies the source revision. No original game files, converted worlds or player data are included. [Report security issues privately](https://github.com/kyaulabs/nextmud/blob/v{{VERSION}}/SECURITY.md).

## ✅ Validation

[Repository checks]({{CHECKS}}) · {{VALIDATION}}

## 📜 Changelog

### [💾](https://github.com/kyaulabs/nextmud/releases/tag/v{{VERSION}}) [{{VERSION}}]({{CHANGES_URL}})

{{COMMITS}}
