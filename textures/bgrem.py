import os
from rembg import remove
from PIL import Image
import io

# Define the directory where the PNG files are stored
directory = './prtl/'

# Loop through all files in the directory
for filename in os.listdir(directory):
    if 'portal' in filename.lower() and filename.endswith('.png'):
        input_path = os.path.join(directory, filename)
        output_path = os.path.join(directory, f"no_bg_{filename}")
        
        with open(input_path, 'rb') as input_file:
            input_data = input_file.read()
            output_data = remove(input_data)

            # Save the processed image
            output_image = Image.open(io.BytesIO(output_data))
            output_image.save(output_path)

            print(f"Processed: {filename} -> {output_path}")
