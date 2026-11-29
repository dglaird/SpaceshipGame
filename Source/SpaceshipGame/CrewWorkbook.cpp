#include "CrewWorkbook.h"

#include "Misc/Crc.h"
#include "Misc/FileHelper.h"

namespace
{
	const TCHAR* Spreadsheet = TEXT("http://schemas.openxmlformats.org/spreadsheetml/2006/main");
	const TCHAR* Relationships = TEXT("http://schemas.openxmlformats.org/package/2006/relationships");
	const TCHAR* Office = TEXT("http://schemas.openxmlformats.org/officeDocument/2006/relationships");

	FString SheetXml(const FCrewWorkbook::FSheet& Sheet)
	{
		FString Xml = FString::Printf(TEXT("<worksheet xmlns=\"%s\"><sheetData>"), Spreadsheet);
		for (const auto& Row : Sheet)
		{
			Xml += TEXT("<row>");
			for (const FString& Value : Row)
			{
				// Inline strings keep names and other user input from becoming formulas.
				FString Escaped = Value.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;"));
				for (int32 Index = Escaped.Len() - 1; Index >= 0; --Index)
				{
					if (Escaped[Index] < 32 && Escaped[Index] != '\n' && Escaped[Index] != '\r' && Escaped[Index] != '\t')
					{
						Escaped.RemoveAt(Index);
					}
				}
				Xml += TEXT("<c t=\"inlineStr\"><is><t xml:space=\"preserve\">") + Escaped + TEXT("</t></is></c>");
			}
			Xml += TEXT("</row>");
		}
		return Xml + TEXT("</sheetData></worksheet>");
	}

	// XLSX is a ZIP archive. Store each XML part without compression.
	void AppendNumber(TArray<uint8>& Buffer, uint32 Value, int32 Bytes)
	{
		for (int32 Index = 0; Index < Bytes; ++Index)
		{
			Buffer.Add(static_cast<uint8>(Value >> (Index * 8)));
		}
	}

	bool SaveParts(const FString& Path, const TMap<FString, FString>& Parts)
	{
		TArray<uint8> Data, Directory;
		for (const auto& Part : Parts)
		{
			const FTCHARToUTF8 Name(*Part.Key), Body(*Part.Value);
			const uint32 Offset = Data.Num(), Size = Body.Length();
			const uint32 CRC = FCrc::MemCrc32(Body.Get(), Size);
			AppendNumber(Data, 0x04034b50, 4);
			AppendNumber(Data, 20, 2);
			AppendNumber(Data, 0, 4); // flags and storage method
			AppendNumber(Data, 0x00210000, 4); // DOS time and 1980-01-01
			AppendNumber(Data, CRC, 4);
			AppendNumber(Data, Size, 4);
			AppendNumber(Data, Size, 4);
			AppendNumber(Data, Name.Length(), 2);
			AppendNumber(Data, 0, 2);
			Data.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
			Data.Append(reinterpret_cast<const uint8*>(Body.Get()), Size);

			AppendNumber(Directory, 0x02014b50, 4);
			AppendNumber(Directory, 20, 2);
			AppendNumber(Directory, 20, 2);
			AppendNumber(Directory, 0, 4);
			AppendNumber(Directory, 0x00210000, 4);
			AppendNumber(Directory, CRC, 4);
			AppendNumber(Directory, Size, 4);
			AppendNumber(Directory, Size, 4);
			AppendNumber(Directory, Name.Length(), 2);
			for (int32 Index = 0; Index < 4; ++Index) AppendNumber(Directory, 0, 2);
			AppendNumber(Directory, 0, 4);
			AppendNumber(Directory, Offset, 4);
			Directory.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
		}
		const uint32 Offset = Data.Num();
		Data.Append(Directory);
		AppendNumber(Data, 0x06054b50, 4);
		AppendNumber(Data, 0, 4);
		AppendNumber(Data, Parts.Num(), 2);
		AppendNumber(Data, Parts.Num(), 2);
		AppendNumber(Data, Directory.Num(), 4);
		AppendNumber(Data, Offset, 4);
		AppendNumber(Data, 0, 2);
		return FFileHelper::SaveArrayToFile(Data, *Path);
	}
}

bool FCrewWorkbook::Save(const FString& Path, const FSheet& Runs, const FSheet& Seats, const FSheet& Profiles)
{
	TMap<FString, FString> Parts;
	FString Types = TEXT("<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
		"<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
		"<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>");
	FString Book = FString::Printf(TEXT("<workbook xmlns=\"%s\" xmlns:r=\"%s\"><sheets>"), Spreadsheet, Office);
	FString Links = FString::Printf(TEXT("<Relationships xmlns=\"%s\">"), Relationships);
	Parts.Add(TEXT("_rels/.rels"), Links + FString::Printf(TEXT("<Relationship Id=\"rId1\" Type=\"%s/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>"), Office));
	const TCHAR* Names[] = { TEXT("Playthroughs"), TEXT("Crew Results"), TEXT("Profiles") };
	const FSheet* Sheets[] = { &Runs, &Seats, &Profiles };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const int32 N = Index + 1;
		const FString Target = FString::Printf(TEXT("worksheets/sheet%d.xml"), N);
		Parts.Add(TEXT("xl/") + Target, SheetXml(*Sheets[Index]));
		Types += FString::Printf(TEXT("<Override PartName=\"/xl/%s\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"), *Target);
		Book += FString::Printf(TEXT("<sheet name=\"%s\" sheetId=\"%d\" r:id=\"rId%d\"/>"), Names[Index], N, N);
		Links += FString::Printf(TEXT("<Relationship Id=\"rId%d\" Type=\"%s/worksheet\" Target=\"%s\"/>"), N, Office, *Target);
	}
	Parts.Add(TEXT("[Content_Types].xml"), Types + TEXT("</Types>"));
	Parts.Add(TEXT("xl/workbook.xml"), Book + TEXT("</sheets></workbook>"));
	Parts.Add(TEXT("xl/_rels/workbook.xml.rels"), Links + TEXT("</Relationships>"));
	return SaveParts(Path, Parts);
}
