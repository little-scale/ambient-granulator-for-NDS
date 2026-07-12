import type { Metadata } from "next";
import { headers } from "next/headers";
import "./globals.css";

export async function generateMetadata(): Promise<Metadata> {
  const requestHeaders = await headers();
  const host = requestHeaders.get("host") ?? "localhost:3000";
  const protocol = requestHeaders.get("x-forwarded-proto") ?? (host.startsWith("localhost") ? "http" : "https");
  const previewImage = `${protocol}://${host}/og.png`;
  const description = "Edit, preview, trim and patch sample banks for the NDS Granulator homebrew ROM.";

  return {
    title: "NDS Granulator Patcher",
    description,
    openGraph: {
      title: "NDS Granulator Patcher",
      description,
      type: "website",
      images: [{ url: previewImage, width: 1731, height: 909, alt: "NDS Granulator Patcher waveform editor" }],
    },
    twitter: {
      card: "summary_large_image",
      title: "NDS Granulator Patcher",
      description,
      images: [previewImage],
    },
  };
}

export default function RootLayout({
  children,
}: Readonly<{
  children: React.ReactNode;
}>) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
